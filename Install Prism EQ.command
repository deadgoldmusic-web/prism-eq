#!/bin/bash
# Double-click this file in Finder to build Prism EQ and open its installer.
cd "$(dirname "$0")"
chmod +x scripts/build-mac.sh
./scripts/build-mac.sh
status=$?
echo
if [[ $status -eq 0 ]]; then
    echo "The installer window should now be open. Follow its steps, then rescan plug-ins in your DAW."
else
    echo "Something went wrong (see the messages above)."
fi
read -n 1 -s -r -p "Press any key to close this window..."
