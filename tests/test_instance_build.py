import importlib.util
from pathlib import Path
import tempfile
import os
from unittest import TestCase, main
spec=importlib.util.spec_from_file_location("prepare_instance",Path(__file__).resolve().parents[1]/"scripts/prepare-instance.py")
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
class InstanceTest(TestCase):
 def test_origins(self):
  self.assertEqual(m.validated_origin("https://chat.example.net"),("https://chat.example.net","chat.example.net"))
  for bad in ("http://chat.example.net","https://chat.example.net:443","https://user@chat.example.net","https://chat.example.net/","https://chat..example.net","https://api.fluxer.app","https://evil.fluxer.com","https://127.0.0.1"):
   with self.assertRaises(ValueError):m.validated_origin(bad)
 def test_isolated_build(self):
  old=os.getcwd()
  try:
   with tempfile.TemporaryDirectory() as d:
    os.chdir(d);Path("src").mkdir();Path("upstream/src").mkdir(parents=True);Path("cmake").mkdir()
    Path("src/instance_build.h").write_text("#pragma once\n")
    Path("src/sample.c").write_text('const char *p="ux0:data/VitaFlux/account";const char *u="https://fluxerusercontent.com/avatars/";')
    Path("upstream/src/sample.c").write_text('const char *p="ux0:data/discord/settings";')
    m.prepare("https://chat.example.net")
    self.assertNotIn("data/VitaFlux",Path("src/sample.c").read_text())
    self.assertIn("https://chat.example.net/media/avatars/",Path("src/sample.c").read_text())
    self.assertNotIn("data/discord",Path("upstream/src/sample.c").read_text())
    self.assertIn("VF_SELFHOST_HOST",Path("src/instance_build.h").read_text())
    with self.assertRaises(ValueError):m.prepare("https://other.example.net")
  finally:os.chdir(old)
if __name__=="__main__":main()
