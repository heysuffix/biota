import subprocess
import sys
from pathlib import Path

cpp = subprocess.check_output([sys.argv[1]], text=True).strip()
python = subprocess.check_output([sys.executable, str(Path(__file__).with_name('wire_python.py'))], text=True).strip()
if cpp != python:
    raise SystemExit('C++ and Python wire fixtures differ')
print('C++ and Python canonical journal match')
