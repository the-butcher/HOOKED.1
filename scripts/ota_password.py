"""Passes OTA_PASSWORD from include/secrets.h to the upload tool."""
import os
import re

Import("env")

with open(os.path.join(env.subst("$PROJECT_INCLUDE_DIR"), "secrets.h"), encoding="utf-8") as file:
    match = re.search(r'^\s*#define\s+OTA_PASSWORD\s+"([A-Za-z0-9]+)"', file.read(), re.MULTILINE)

if match is None:
    raise SystemExit("include/secrets.h needs an OTA_PASSWORD, letters and digits only")

# the debug output of espota.py would print the password
flags = [flag for flag in env["UPLOADERFLAGS"] if flag != "--debug"]
env.Replace(UPLOADERFLAGS=flags + ["--auth", match.group(1)])
