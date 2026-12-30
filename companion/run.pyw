"""Starts the companion app without a console window (used when it starts with Windows)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

if "--cpu-helper" in sys.argv[1:]:   # the .exe is its own CPU temperature helper (cpu_temp.py starts it)
    from streamdeck_companion.cpu_temp_helper import main  # noqa: E402
    sys.exit(main())

from streamdeck_companion.app import main  # noqa: E402

main(["--show"] if "--show" in sys.argv[1:] else [])   # the installed app's shortcuts ask for the window
