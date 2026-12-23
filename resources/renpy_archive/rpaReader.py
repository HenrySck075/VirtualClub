import pickle
import sys
import zlib
import os

DEBUG = False


def _debug(*values):
    if DEBUG:
        print("[rpaReader]", *values, file=sys.stderr)


def read_rpa_index(rpa_path):
    _debug("reading archive index:", rpa_path)
    with open(rpa_path, "rb") as f:
        # Read the header line
        header = f.readline().decode('utf-8').strip()
        
        if not header.startswith("RPA-"):
            raise ValueError("Not a valid Ren'Py archive.")
        
        version = header.split("-")[1].split(" ")[0]
        _debug("archive header:", header)
        
        if version == "3.0":
            # Extract the offset of the index table (in hex) and the obfuscation key
            _, offset_hex, key_hex = header.split(" ")
            offset = int(offset_hex, 16)
            key = int(key_hex, 16)
            
            # Jump straight to the index table
            f.seek(offset)
            compressed_index = f.read()
            
            # 1. Decompress and parse the pickle directly (it's not XORed!)
            raw_index = pickle.loads(zlib.decompress(compressed_index))
            _debug("decompressed RPA v3 index with", len(raw_index), "entries")
            
            # 2. De-obfuscate the individual inner values using the key
            index = {}
            for filename, entries in raw_index.items():
                index[filename] = []
                for entry in entries:
                    # RPAv3 entries can be 2 or 3 element tuples: (offset, length, [prefix])
                    #offset ^ key
                    if len(entry) == 3:
                        off, length, prefix = entry
                        index[filename].append((off ^ key, length ^ key, prefix))
                    else:
                        off, length = entry
                        index[filename].append((off ^ key, length ^ key, b""))
            
        elif version == "2.0":
            offset_hex = header.split(" ")[1]
            offset = int(offset_hex, 16)
            
            f.seek(offset)
            index = pickle.loads(f.read())
            _debug("loaded RPA v2 index with", len(index), "entries")
        else:
            raise NotImplementedError(f"Unsupported RPA version: {header}")
            
        return index

def extract_single_file(rpa_path, target_filename, index=None):
    _debug("extracting", target_filename, "from", rpa_path)
    if index is None:
        index = read_rpa_index(rpa_path)
        
    if target_filename not in index:
        raise FileNotFoundError(f"'{target_filename}' not found in archive.")
        
    # Grab the first match entry
    offset, length, _ = index[target_filename][0]
    _debug("reading archive bytes at offset", offset, "length", length)
    
    with open(rpa_path, "rb") as src:
        src.seek(offset)
        return src.read(length)
