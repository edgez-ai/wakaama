#!/usr/bin/env python3
"""Test shared objects and the STM32 camera adapter without vendor SDKs."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest
ROOT = Path(__file__).resolve().parents[3]
DEVICE = ROOT / "examples/device"
CC = os.environ.get("CC", "cc")
class EdgezPort(unittest.TestCase):
    def test_camera(self):
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / 'camera'
            subprocess.run([CC, '-std=c11', '-Wall', '-Wextra', '-Werror',
                '-Wno-unused-parameter', '-fsanitize=address,undefined', '-DLWM2M_CLIENT_MODE',
                '-I'+str(DEVICE/'tests/native'),
                '-I'+str(DEVICE/'common'),
                '-I'+str(ROOT/'include'),
                str(DEVICE/'common/halow_camera.c'),
                str(DEVICE/'ports/stm32n6/camera_stm32n6.c'),
                str(DEVICE/'tests/native/camera.c'), '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)

    def test_connection(self):
        self.check_state_machine('connection', 'halow_connection.c')

    def test_sleep(self):
        self.check_state_machine('sleep', 'halow_sleep.c')

    def check_state_machine(self, name, source):
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / name
            subprocess.run([CC, '-std=c11', '-Wall', '-Wextra', '-Werror',
                '-fsanitize=address,undefined', '-DLWM2M_CLIENT_MODE',
                '-I'+str(DEVICE/'common'),
                '-I'+str(ROOT/'include'),
                str(DEVICE/'common'/source),
                str(DEVICE/'tests/native'/(name+'.c')), '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)
if __name__ == '__main__': unittest.main()
