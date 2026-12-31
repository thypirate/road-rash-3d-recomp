#!/usr/bin/env python3
"""Run the shared port-common/kit/check_kit_options.py checker."""
import os
import runpy
import sys

sys.argv[0] = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..",
                           "port-common", "kit", "check_kit_options.py")
runpy.run_path(sys.argv[0], run_name="__main__")
