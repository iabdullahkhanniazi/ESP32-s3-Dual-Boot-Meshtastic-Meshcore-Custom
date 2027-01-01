#!/usr/bin/env python3
"""ARS-AKN dual mesh radio: installs the startup menu, Meshtastic and MeshCore on an ESP32-S3 N16R8 board.

Run it with:  python3 install.py      (Windows: double-click install-windows.bat)
It fetches Espressif's flashing tool the first time, finds the board, checks it and asks before erasing anything.
"""
import hashlib, os, subprocess, sys, tempfile, venv

HERE = os.path.dirname(os.path.abspath(__file__))
FW = os.path.join(HERE, "firmware")
TOOLS = os.path.join(HERE, ".installer")
PY = os.path.join(TOOLS, "Scripts", "python.exe") if os.name == "nt" else os.path.join(TOOLS, "bin", "python")
START = [("0x0", "bootloader.bin"), ("0x8000", "partitions.bin")]
APPS = [("0x10000", "menu.bin"), ("0x110000", "meshtastic.bin"), ("0x710000", "meshcore.bin")]


def stop(text):
    print("\n" + text)
    sys.exit(1)


def check_files():
    with open(os.path.join(FW, "SHA256SUMS")) as f:
        sums = {name: value for value, name in (line.split() for line in f if line.strip())}
    for _, name in START + APPS:
        path = os.path.join(FW, name)
        if not os.path.exists(path):
            stop(f"{name} is missing. Download the package again and unpack all of it.")
        with open(path, "rb") as f:
            if hashlib.sha256(f.read()).hexdigest() != sums.get(name):
                stop(f"{name} is damaged. Download the package again.")


def get_tool():
    if not os.path.exists(PY) or subprocess.run([PY, "-c", "import esptool, serial"], capture_output=True).returncode:
        print("Getting the flashing tool (first time only, needs internet)...")
        try:
            venv.create(TOOLS, with_pip=True, clear=True)
        except Exception as e:
            stop(f"Python could not prepare its tools: {e}\nOn Debian, Ubuntu or Raspberry Pi OS run: sudo apt install python3-venv")
        if subprocess.run([PY, "-m", "pip", "install", "-q", "--disable-pip-version-check", "esptool>=4.8,<6"]).returncode:
            stop("The flashing tool could not be downloaded. Check your internet connection and try again.")


def tool(port, *args, quiet=False):
    new = subprocess.run([PY, "-c", "import esptool; print(esptool.__version__)"], capture_output=True, text=True).stdout.strip() >= "5"
    command = args[0] if new else args[0].replace("-", "_")
    cmd = [PY, "-m", "esptool", "--chip", "esp32s3", "--port", port, "--baud", "921600", command, *args[1:]]
    r = subprocess.run(cmd, capture_output=quiet, text=True)
    return r.returncode == 0, (r.stdout or "") + (r.stderr or "") if quiet else ""


def find_port():
    code = "from serial.tools.list_ports import comports\nfor p in comports():\n    if p.vid: print(p.device, p.vid, p.description, sep='\\t')"
    while True:
        out = subprocess.run([PY, "-c", code], capture_output=True, text=True).stdout
        ports = [line.split("\t") for line in out.splitlines()]
        if len(ports) == 1:
            return ports[0][0]
        if not ports:
            input("\nNo board found. Plug it in with a USB data cable, using the port marked COM or UART, then press Enter.")
            continue
        print("\nMore than one USB device is connected. Which one is the board? (Unplug the others if you are not sure.)")
        for i, p in enumerate(ports, 1):
            print(f"  {i}. {p[0]}  {p[2]}")
        a = input("Number: ").strip()
        if a.isdigit() and 1 <= int(a) <= len(ports):
            return ports[int(a) - 1][0]


def check_board(port):
    ok, out = tool(port, "flash-id", quiet=True)
    if not ok:
        stop(f"The board on {port} did not answer.\n- Use the port marked COM or UART.\n- Close any program that is using the board.\n"
             "- Hold BOOT, press RST once, let go of BOOT, then run this again.\n- On Linux you may need: sudo usermod -aG dialout $USER (then log in again)\n\n" + out[-400:])
    if "16MB" not in out:
        stop("This board does not have 16 MB of flash, so this package does not fit. You need an ESP32-S3 N16R8.")
    if "PSRAM 8MB" not in out:
        stop("This board does not have 8 MB of built-in PSRAM. You need an ESP32-S3 N16R8.")
    print("Board: ESP32-S3 N16R8, good.")


def already_installed(port):
    with open(os.path.join(FW, "partitions.bin"), "rb") as f:
        ours = f.read()
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "table.bin")
        ok, out = tool(port, "read-flash", "0x8000", str(len(ours)), path, quiet=True)
        if not ok:
            stop("The board stopped answering. Unplug it, plug it in again and run this once more.\n\n" + out[-400:])
        with open(path, "rb") as f:
            return f.read() == ours


def main():
    print("ARS-AKN dual mesh radio installer\n")
    check_files()
    get_tool()
    port = sys.argv[1] if len(sys.argv) > 1 else find_port()
    print(f"Checking the board on {port}...")
    check_board(port)
    files = START + APPS
    if already_installed(port):
        print("\nThis board already has the ARS-AKN setup.\n  1. Update it and keep settings, keys and messages\n  2. Erase everything and start fresh")
        a = input("Number (Enter = 1): ").strip() or "1"
        if a not in ("1", "2"):
            stop("Stopped. Nothing was changed.")
        fresh = a == "2"
        if not fresh:
            files = APPS
    else:
        fresh = True
    if fresh:
        print("\nThis ERASES EVERYTHING now on the board, including any settings, keys and messages.")
        if input("Type ERASE to go on: ").strip().upper() != "ERASE":
            stop("Stopped. Nothing was changed.")
        if not tool(port, "erase-flash")[0]:
            stop("Erasing failed. Plug the board in again and run this once more.")
    parts = [x for address, name in files for x in (address, os.path.join(FW, name))]
    if not tool(port, "write-flash", *parts)[0]:
        stop("Installing failed, so the board may not start yet. Plug it in again, straight into the computer or another hub, and run this once more.")
    print("\nInstalled. Press RST on the board: the ARS-AKN menu should appear.")
    if fresh:
        print("Next: follow 'First start' in README.md.")


if __name__ == "__main__":
    try:
        main()
    except (KeyboardInterrupt, EOFError):
        stop("Stopped.")
