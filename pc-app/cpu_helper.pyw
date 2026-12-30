"""Starts the CPU temperature helper without a console window (Windows runs this with administrator rights)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from streamdeck_companion.cpu_temp_helper import main  # noqa: E402

sys.exit(main())
