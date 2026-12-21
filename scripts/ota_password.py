"""Passes the update password from ota_password.txt to the upload tool."""
import os
import re

Import("env")

path = os.path.join(env.subst("$PROJECT_DIR"), "ota_password.txt")
password = ""
if os.path.isfile(path):
    with open(path, encoding="utf-8-sig") as file:
        password = file.read().strip()

# the debug output of espota.py would print the password
flags = [flag for flag in env["UPLOADERFLAGS"] if flag != "--debug"]

if re.fullmatch(r"[A-Za-z0-9]{8,32}", password):
    env.Replace(UPLOADERFLAGS=flags + ["--auth", password])
else:
    def stop(*args, **kwargs):
        raise SystemExit("ota_password.txt needs the update password from the Wi-Fi setup, 8 to 32 letters and digits")
    env.Replace(UPLOADERFLAGS=flags)
    env.AddPreAction("upload", stop)
