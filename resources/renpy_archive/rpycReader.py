import ast
import os
import struct
import zlib
import pickle
import io
import sys

DEBUG = False


def _debug(*values):
    if DEBUG:
        print("[rpycReader]", *values, file=sys.stderr)


class PyExpr(str):
    "Mocks renpy.ast.PyExpr, which inherits from str/unicode."
    def __new__(cls, value, *args, **kwargs):
        # pickle passes the raw string value to the constructor first
        return super().__new__(cls, value)

    def __setstate__(self, state):
        # Store metadata dictionary if present, without losing the string value
        if isinstance(state, dict):
            self.__dict__.update(state)
# balls
def hash32(s):
    "Computes a deterministic 32-bit integer hash of a string, matching the native Cython implementation used by Ren'Py."
    # Force the input to a UTF-8 byte string if it's a standard Python string
    if isinstance(s, str):
        s = s.encode("utf-8")
        
    # Initialize the hash value (using FNV-1a or Jenkins initial style values)
    h = 0
    
    for byte in s:
        h += byte
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= (h >> 6)
        
    # Final mixing steps to distribute the entropy cleanly across 32 bits
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= (h >> 11)
    h = (h + (h << 15)) & 0xFFFFFFFF
    
    return h
class PyCode(object):
    def __setstate__(self, state):
        col_offset = 0; py = 2; hashcode = None;

        match state:
            case (_, source, location, mode, py, hashcode, col_offset): pass
            case (_, source, location, mode, py, hashcode): pass
            case (_, source, location, mode, py): pass
            case (_, source, location, mode): pass
            case _: raise Exception("Invalid state:", state)

        self.py = py
        self.col_offset = col_offset
        self.source = source
        self.filename = location[0]
        self.linenumber = location[1]
        self.mode = mode
        
        
        #if hashcode is None:
        #    if isinstance(source, PyExpr):
        #        hashcode = source.hashcode # type: ignore
        #    else: 
        #        hashcode = hash32(source)

        #self.hashcode = hashcode
        self.bytecode = None

    def __repr__(self):
        return f"<PyCode source={repr(self.source)}, filename={repr(self.filename)}, linenumber={self.linenumber}, mode={repr(self.mode)}, py={self.py}, col_offset={self.col_offset}>"

class MockRenpyObject:
    def __init__(self, *args, **kwargs):
        pass
    
    def __setstate__(self, state):
        if isinstance(state, dict):
            self.__dict__.update(state)
        elif isinstance(state, tuple):
            # Standard node fallback
            if len(state) == 2 and isinstance(state[1], dict):
                self.__dict__.update(state[1])
            # PyCode specific serialization tuple: (version, source, location, mode)
            elif len(state) == 4:
                self.source = state[1]
                self.location = state[2]
                self.mode = state[3]

    def __repr__(self):
        attrs = ", ".join(f"{k}={repr(v) if v!=self else '<self>'}" for k, v in self.__dict__.items() if not k.startswith('_'))
        return f"<{self.__class__.__name__} {attrs}>"

class RevertableDict(dict):
    def __setstate__(self, state):
        if isinstance(state, dict):
            self.update(state)
        elif isinstance(state, tuple) and len(state) == 2 and isinstance(state[1], dict):
            self.update(state[1])

class RevertableList(list):
    def __setstate__(self, state):
        if isinstance(state, (list, tuple)):
            self.extend(state)
        elif isinstance(state, tuple) and len(state) == 2 and isinstance(state[1], (list, tuple)):
            self.extend(state[1])

class RevertableSet(set):
    def __setstate__(self, state):
        if isinstance(state, (set, frozenset, list, tuple)):
            self.update(state)

REVERTABLE_TYPES = {
    "RevertableDict": RevertableDict,
    "RevertableList": RevertableList,
    "RevertableSet": RevertableSet,
    "RevertableDefaultDict": RevertableDict,
    "RevertableOrderedDict": RevertableDict,
}

class RenpyUnpickler(pickle.Unpickler):
    def find_class(self, module, name):
        mod = module or ""
        if name == "PyExpr":
            return PyExpr
        if name == "PyCode":
            return PyCode
        if name in REVERTABLE_TYPES:
            return REVERTABLE_TYPES[name]
        if mod.startswith("renpy") or name.startswith("renpy"):
            _debug("replacing Ren'Py class with mock:", mod, name)
            return type(name, (MockRenpyObject,), {})
        try:
            return super().find_class(module, name)
        except Exception:
            _debug("replacing unresolved pickle class with mock:", mod, name)
            return type(name, (MockRenpyObject,), {})

def peek_rpyc_file(filepath):
    _debug("reading compiled script:", filepath)
    with open(filepath, "rb") as f:
        return peek_rpyc(f)

def peek_rpyc(f):
    if not isinstance(f, io.BufferedIOBase):
        f = io.BytesIO(f)

    if f.read(10) != b"RENPY RPC2":
        raise ValueError("Unsupported or invalid .rpyc file header")
    
    slots = {}
    while True:
        slot_bytes = f.read(12)
        if len(slot_bytes) < 12: break
        slot, start, length = struct.unpack("<III", slot_bytes)
        if slot == 0: break
        slots[slot] = (start, length)
    _debug("compiled script slots:", slots)
        
    if 1 not in slots: raise ValueError("Missing slot 1")
        
    start, length = slots[1]
    f.seek(start)
    decompressed_bytes = zlib.decompress(f.read(length))
    _debug("decompressed script payload:", len(decompressed_bytes), "bytes")
    result = RenpyUnpickler(io.BytesIO(decompressed_bytes)).load()
    _debug("unpickled script payload:", type(result).__name__)
    return result

def walk_and_inspect(statements):
    "Recursively drills down into Init blocks to pull out variables."
    if not isinstance(statements, list):
        statements = [statements]
        
    one = True
    for stmt in statements:
        node_type = type(stmt).__name__

        _debug("statement:", stmt)
        
        # If it's an Init wrapper, dive into its internal statement block
        #if node_type == "Init" and hasattr(stmt, 'block'):
        #    walk_and_inspect(stmt.block)
            
        # Target your define / default values
        if node_type in ("Define", "Default"):
            varname = getattr(stmt, 'varname', 'Unknown')
            
            # Extract code source from PyCode object cleanly now
            code_obj = getattr(stmt, 'code', None)
            code_str = getattr(code_obj, 'source', str(code_obj))
            if one:
                _debug("first code metadata:", code_str.__dict__)
                one = False
            
            _debug(f"[{node_type}] {varname} = {code_str}")
            
        elif node_type == "Python":
            code_obj = getattr(stmt, 'code', None)
            code_str = getattr(code_obj, 'source', str(code_obj))
            _debug(f"[Python] {code_str.strip()}")

def get_rpyc_statements(unpickled_data):
    if isinstance(unpickled_data, tuple) and len(unpickled_data) == 2:
        _, statements = unpickled_data
    else:
        statements = unpickled_data

    return statements if isinstance(statements, list) else [statements]

def lookup_defines(stmts, requested_defines):
    defines = {}
    _debug("looking up defines:", requested_defines)

    for statement in stmts:
        node_type = type(statement).__name__
        if node_type == "Init" and hasattr(statement, 'block'):
            defines.update(lookup_defines(statement.block, requested_defines))
        elif node_type in ("Define", "Default"):
            store = getattr(statement, "store", "store")
            store = store.removeprefix("store.")
            if store == "store": store = ""

            if store in requested_defines:
                varname = getattr(statement, "varname", "")
                if varname in requested_defines[store]:
                    code_obj = getattr(statement, "code", None)
                    code_str = getattr(code_obj, "source", str(code_obj))

                    _debug("evaluating define:", varname, "=", code_str)

                    defines[(store+"." if store != "" else "")+varname] = eval(code_str) # bit scary but what am i supposed to do
    _debug("resolved defines:", defines)
    return defines

def _is_image_path(value):
    if not isinstance(value, str) or not value:
        return False
    return os.path.splitext(value)[1].lower() in (
        ".png", ".jpg", ".jpeg", ".webp", ".avif", ".bmp", ".gif"
    )

def _evaluate_string_expression(source):
    try:
        expression = ast.parse(source, mode="eval").body

        def evaluate(node):
            if isinstance(node, ast.Constant) and isinstance(node.value, str):
                return node.value
            if isinstance(node, ast.BinOp) and isinstance(node.op, ast.Add):
                left = evaluate(node.left)
                right = evaluate(node.right)
                return left + right
            raise ValueError("Not a string literal expression")

        return evaluate(expression)
    except (SyntaxError, ValueError):
        return None

def _find_image_path_statement(value, seen):
    if isinstance(value, str):
        return value if _is_image_path(value) else None
    if value is None or isinstance(value, (bytes, int, float, bool)):
        return None

    identity = id(value)
    if identity in seen:
        return None
    seen.add(identity)

    if isinstance(value, dict):
        children = value.values()
    elif isinstance(value, (list, tuple, set)):
        children = value
    else:
        attributes = getattr(value, "__dict__", None)
        if not isinstance(attributes, dict):
            return None
        children = attributes.values()

    for child in children:
        path = _find_image_path_statement(child, seen)
        if path is not None:
            return path
    return None

def find_menu_logo_path(stmts):
    _debug("searching script statements for menu_logo image")
    seen = set()

    def find_image(node):
        if isinstance(node, (str, bytes, int, float, bool)) or node is None:
            return None
        identity = id(node)
        if identity in seen:
            return None
        seen.add(identity)

        if isinstance(node, dict):
            children = node.values()
        elif isinstance(node, (list, tuple, set)):
            children = node
        else:
            attributes = getattr(node, "__dict__", None)
            if not isinstance(attributes, dict):
                return None
            children = attributes.values()

            if (type(node).__name__ == "Image"
                    and getattr(node, "imgname", None) == "menu_logo"):
                code = getattr(node, "code", None)
                source = getattr(code, "source", None)
                if isinstance(source, str):
                    candidate = _evaluate_string_expression(source)
                    if _is_image_path(candidate):
                        _debug("found menu logo from image expression:", candidate)
                        return candidate

                atlBlock = getattr(node, "atl", None)
                if atlBlock is not None:
                    path = _find_image_path_statement(
                        getattr(atlBlock, "statements", None), set())
                else:
                    path = None
                if path is not None:
                    _debug("found menu logo from ATL block:", path)
                    return path

        for child in children:
            path = find_image(child)
            if path is not None:
                return path
        return None

    return find_image(stmts)

if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Usage: python rpycReader.py <path_to_rpyc_file>")
        sys.exit(1)

    rpyc_path = sys.argv[1]
    unpickled_data = peek_rpyc_file(rpyc_path)
    statements = get_rpyc_statements(unpickled_data)
    
    print(f"Unpickled {len(statements)} top-level statements from {rpyc_path}.")
    
    walk_and_inspect(statements)
