function Component() {}

Component.prototype.createOperations = function() {
    component.createOperations();

    if (systemInfo.productType !== "windows")
        return;

    component.addElevatedOperation(
        "Execute",
        "{0,1638,3010}",
        "@TargetDir@/bin/vc_redist.x64.exe",
        "/install",
        "/quiet",
        "/norestart"
    );
    component.addElevatedOperation(
        "Execute",
        "{0,1638,3010}",
        "reg.exe",
        "add",
        "HKLM\\SYSTEM\\CurrentControlSet\\Control\\FileSystem",
        "/v",
        "LongPathsEnabled",
        "/t",
        "REG_DWORD",
        "/d",
        "1",
        "/f"
    );
    component.addElevatedOperation(
        "Execute",
        "{0,1638,3010}",
        "msiexec.exe",
        "/i",
        "@TargetDir@/WinFsp.msi",
        "/qn",
        "/norestart"
    );
};
