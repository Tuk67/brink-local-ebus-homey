#!/usr/bin/env python3
import sys
import os
import requests
from requests.auth import HTTPBasicAuth

def main():
    print("Custom HTTP Upload Script")
    token = os.environ.get("BRINK_BEARER_TOKEN", "")
    if token:
        if len(sys.argv) != 3:
            print("Usage with BRINK_BEARER_TOKEN: upload_http.py <IP> <firmware.bin>")
            sys.exit(1)
        ip = sys.argv[1]
        firmware_path = sys.argv[2]
        auth = None
        headers = {
            "Content-Type": "application/octet-stream",
            "Authorization": f"Bearer {token}",
        }
    elif len(sys.argv) == 5:
        ip = sys.argv[1]
        user = sys.argv[2]
        password = sys.argv[3]
        firmware_path = sys.argv[4]
        auth = HTTPBasicAuth(user, password)
        headers = {"Content-Type": "application/octet-stream"}
    else:
        print("Secure usage: set BRINK_BEARER_TOKEN, then upload_http.py <IP> <firmware.bin>")
        print("Legacy usage: upload_http.py <IP> <username> <password> <firmware.bin>")
        sys.exit(1)

    url = f"http://{ip}/api/v1/upgrade/upload"

    print(f"Uploading {firmware_path} to {url} ...")

    with open(firmware_path, 'rb') as f:
        response = requests.post(
            url,
            data=f,
            headers=headers,
            auth=auth,
            timeout=60
        )

    if response.status_code == 200:
        print("Upload OK")
        print(response.text)
    else:
        print(f"Upload FAILED: {response.status_code}")
        print(response.text)
        sys.exit(1)


if __name__ == "__main__":
    main()
