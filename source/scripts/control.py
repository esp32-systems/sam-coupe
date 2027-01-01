#!/usr/bin/env python3
#
#       control.py is shared by all the emulators, and is in source/shared/scripts. This runs it with this
#       system's machine.py, or is it, for a script that says "import control".
#
import importlib.util,os,sys

HERE = os.path.dirname(os.path.abspath(__file__))
SHARED = os.path.join(HERE,"..","shared","scripts","control.py")
if not os.path.exists(SHARED): sys.exit("source/shared is empty : git submodule update --init")
if HERE not in sys.path: sys.path.insert(0,HERE)
spec = importlib.util.spec_from_file_location(__name__,SHARED)
sys.modules[__name__] = module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
