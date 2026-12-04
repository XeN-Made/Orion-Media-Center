#!/usr/bin/env bash
# ps5-native-app-boilerplate - FTP development deployment and cleanup.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds the app folder and publishes it below /data/homebrew, or removes
# only the current title's staged files. Files are uploaded under ignored
# temporary names and promoted individually.

set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
action=${1:-deploy}
host=${PS5_HOST:-}
port=${FTP_PORT:-2121}
user=${PS5_FTP_USER:-anonymous}
password=${PS5_FTP_PASSWORD:-codex}

[[ $# -le 1 && ($action == deploy || $action == undeploy) ]] || {
    echo "usage: tools/deploy.sh [undeploy]" >&2
    exit 2
}
# The app folder is the only output; a format left in an old .env is refused.
[[ $action == undeploy || ${DEPLOY_FORMAT:-folder} == folder ]] || {
    echo "DEPLOY_FORMAT is gone: the app folder is the only deploy output" >&2
    exit 2
}
[[ $host =~ ^[A-Za-z0-9][A-Za-z0-9.-]*$ ]] || {
    echo "PS5_HOST must be an IPv4 address or hostname" >&2
    exit 2
}
[[ $port =~ ^[0-9]+$ ]] && (( 10#$port >= 1 && 10#$port <= 65535 )) || {
    echo "FTP_PORT must be between 1 and 65535" >&2
    exit 2
}
command -v make >/dev/null || { echo "missing required command: make" >&2; exit 2; }
command -v python3 >/dev/null || { echo "missing required command: python3" >&2; exit 2; }

title_id=$(python3 - "$root/sce_sys/param.json" <<'PY'
import json, re, sys
with open(sys.argv[1], encoding="utf-8") as source:
    title_id = json.load(source)["titleId"]
if not re.fullmatch(r"PPSA\d{5}", title_id):
    raise SystemExit("param.json contains an invalid titleId")
print(title_id)
PY
)
base_url="ftp://$host:$port/data/homebrew"

if [[ $action == undeploy ]]; then
    printf '==> [undeploy] Title: %s\n' "$title_id"
    printf '==> [undeploy] Folder: %s/%s/\n' "$base_url" "$title_id"
    printf '==> [undeploy] Images: %s/%s.{ffpkg,ffpfsc}\n' "$base_url" "$title_id"

    if [[ ${DEPLOY_DRY_RUN:-0} == 1 ]]; then
        echo "==> [undeploy] Dry run complete; no network request was sent"
        exit 0
    fi

    python3 - "$host" "$port" "$user" "$password" "$title_id" <<'PY'
from ftplib import FTP, error_perm
from posixpath import join
import sys

host, port, user, password, title_id = sys.argv[1:]
homebrew_root = "/data/homebrew"


def reply_code(error):
    return str(error).split(maxsplit=1)[0]


def list_names(ftp, path):
    previous = ftp.pwd()
    ftp.cwd(path)
    try:
        return [name for name, _ in ftp.mlsd() if name not in {".", ".."}]
    finally:
        ftp.cwd(previous)


def validate_name(name):
    if not name or name in {".", ".."} or "/" in name or "\r" in name or "\n" in name:
        raise RuntimeError(f"unsafe FTP entry name: {name!r}")


def remove_entry(ftp, path):
    try:
        # ftpsrv implements DELE with POSIX remove(), which safely unlinks files,
        # symlinks, and empty directories before recursion is considered.
        ftp.sendcmd(f"DELE {path}")
        print(f"Removed: {path}")
        return True
    except error_perm as error:
        message = str(error)
        if reply_code(error) == "550" and "No such file or directory" in message:
            return False
        # Other ftpsrv builds refuse DELE on any directory ("Not a regular file").
        if reply_code(error) != "550" or not (
            "Directory not empty" in message or "Not a regular file" in message
        ):
            raise

    for name in list_names(ftp, path):
        validate_name(name)
        remove_entry(ftp, join(path, name))
    ftp.rmd(path)
    print(f"Removed directory: {path}")
    return True


with FTP() as ftp:
    ftp.connect(host, int(port), timeout=15)
    ftp.login(user, password)
    removed = remove_entry(ftp, join(homebrew_root, title_id))
    # No image is built any more; one left by an older build is still removed.
    for suffix in ("ffpkg", "ffpfsc"):
        removed |= remove_entry(ftp, join(homebrew_root, f"{title_id}.{suffix}"))
        removed |= remove_entry(ftp, join(homebrew_root, f".{title_id}.{suffix}.upload"))
    try:
        ftp.quit()
    except (EOFError, OSError):
        pass

if removed:
    print(f"Undeployment complete: {title_id}")
else:
    print(f"Nothing staged for {title_id}")
PY
    exit 0
fi

echo "==> [deploy] Building the app folder"
make -C "$root" --no-print-directory app

artifact="$root/dist/$title_id"
[[ -d $artifact ]] || {
    echo "missing deployment folder: $artifact" >&2
    exit 2
}
[[ -s $artifact/eboot.bin && -s $artifact/sce_sys/param.json ]] || {
    echo "deployment folder is missing eboot.bin or sce_sys/param.json" >&2
    exit 2
}
mapfile -d '' files < <(
    find "$artifact" -type f \
        ! -path "$artifact/eboot.bin" \
        ! -path "$artifact/sce_sys/param.json" \
        -print0 | sort -z
)
files+=("$artifact/eboot.bin" "$artifact/sce_sys/param.json")
total=${#files[@]}
printf '==> [deploy] Target: %s/%s/\n' "$base_url" "$title_id"

if [[ ${DEPLOY_DRY_RUN:-0} == 1 ]]; then
    echo "==> [deploy] Would publish $total files; eboot.bin and param.json are last"
    echo "==> [deploy] Dry run complete; no network request was sent"
    exit 0
fi

# Replacing the files of a title that is running pulls them from under it.
# A running title has its sandbox at /mnt/sandbox/<TITLE_ID>_000, and only
# while it runs: that folder says whether it is closed.
python3 - "$host" "$port" "$user" "$password" "$title_id" "${DEPLOY_UNCHECKED:-0}" <<'PY'
from ftplib import FTP, all_errors
import sys

host, port, user, password, title_id, unchecked = sys.argv[1:]
with FTP() as ftp:
    ftp.connect(host, int(port), timeout=15)
    ftp.login(user, password)
    try:
        ftp.cwd("/mnt/sandbox")
        running = [name for name, _ in ftp.mlsd() if name.startswith(title_id + "_")]
    except all_errors as error:
        # Not knowing is not "closed": a server that does not show the
        # sandboxes cannot say, and the files are not pulled from under a
        # title on a guess. DEPLOY_UNCHECKED=1 deploys all the same.
        if unchecked != "1":
            raise SystemExit(
                f"cannot tell whether {title_id} is running ({error}): close it and set "
                "DEPLOY_UNCHECKED=1 to deploy without the check"
            )
        print(f"==> [deploy] could not check whether {title_id} is running; deploying unchecked")
        running = None
if running:
    raise SystemExit(f"{title_id} is running on the console: close it, then deploy again")
if running is not None:
    print(f"==> [deploy] {title_id} is closed on the console")
PY

python3 - "$host" "$port" "$user" "$password" "$title_id" "$artifact" <<'PY'
from ftplib import FTP, error_perm
from io import BytesIO
from pathlib import Path
from posixpath import dirname, join
import sys

host, port, user, password, title_id, artifact_name = sys.argv[1:]
homebrew_root = "/data/homebrew"
# The files this script uploaded, a path a line, kept beside them.
MANIFEST = ".deployed-files.txt"


def reply_code(error):
    return str(error).split(maxsplit=1)[0]


def list_names(ftp, path):
    previous = ftp.pwd()
    ftp.cwd(path)
    try:
        return {name for name, _ in ftp.mlsd() if name not in {".", ".."}}
    finally:
        ftp.cwd(previous)


def ensure_directory(ftp, path):
    current = ""
    for component in path.strip("/").split("/"):
        current += f"/{component}"
        try:
            ftp.mkd(current)
        except error_perm as error:
            if reply_code(error) != "550":
                raise
            previous = ftp.pwd()
            try:
                ftp.cwd(current)
            finally:
                ftp.cwd(previous)


def remove_if_present(ftp, path):
    try:
        # ftpsrv returns 226 for a successful DELE. FTP.sendcmd accepts every
        # valid 2xx completion while ftplib.FTP.delete only permits 200/250.
        ftp.sendcmd(f"DELE {path}")
        return True
    except error_perm as error:
        text = str(error).lower()
        if reply_code(error) == "550" and ("no such" in text or "not found" in text):
            return False
        raise


def read_manifest(ftp, path):
    """The paths the last deploy listed; none when it left no list."""
    chunks = []
    try:
        ftp.retrbinary(f"RETR {path}", chunks.append)
    except error_perm as error:
        if reply_code(error) == "550":
            return set()
        raise
    names = set()
    for line in b"".join(chunks).decode("utf-8", "replace").splitlines():
        parts = line.split("/")
        # A list is only ever this script's; a line that would leave the
        # title's folder is not acted on all the same.
        if line and not line.startswith("/") and ".." not in parts and "" not in parts:
            names.add(line)
    return names


def upload_atomic(ftp, local, remote):
    directory = dirname(remote)
    temporary = join(directory, f".{remote.rsplit('/', 1)[-1]}.upload")
    ensure_directory(ftp, directory)
    remove_if_present(ftp, temporary)
    with local.open("rb") as source:
        ftp.storbinary(f"STOR {temporary}", source, blocksize=256 * 1024)
    remove_if_present(ftp, remote)
    ftp.rename(temporary, remote)


with FTP() as ftp:
    ftp.connect(host, int(port), timeout=15)
    ftp.login(user, password)
    artifact = Path(artifact_name)
    critical = [artifact / "eboot.bin", artifact / "sce_sys/param.json"]
    files = sorted(
        path for path in artifact.rglob("*")
        if path.is_file() and path not in critical
    ) + critical
    print(f"==> [deploy] Publishing {len(files)} files; eboot.bin and param.json are last")
    remote_root = join(homebrew_root, title_id)
    for index, local in enumerate(files, 1):
        relative = local.relative_to(artifact).as_posix()
        if "\n" in relative or "\r" in relative:
            raise RuntimeError(f"deployment paths cannot contain newlines: {relative!r}")
        print(f"==> [deploy] [{index}/{len(files)}] {relative}")
        upload_atomic(ftp, local, join(remote_root, relative))
    if "eboot.bin" not in list_names(ftp, remote_root):
        raise RuntimeError("FTP upload completed but eboot.bin is not listed")
    if "param.json" not in list_names(ftp, join(remote_root, "sce_sys")):
        raise RuntimeError("FTP upload completed but param.json is not listed")
    # What the last deploy put there and this build no longer has is removed.
    # Only what that deploy listed: the app and its helper keep files of
    # their own in this folder, and those are not the build's to delete.
    published = {local.relative_to(artifact).as_posix() for local in files}
    manifest = join(remote_root, MANIFEST)
    for relative in sorted(read_manifest(ftp, manifest) - published):
        if remove_if_present(ftp, join(remote_root, relative)):
            print(f"==> [deploy] removed (no longer built): {relative}")
    listing = "".join(f"{relative}\n" for relative in sorted(published)).encode("utf-8")
    temporary = join(remote_root, f".{MANIFEST}.upload")
    remove_if_present(ftp, temporary)
    ftp.storbinary(f"STOR {temporary}", BytesIO(listing))
    remove_if_present(ftp, manifest)
    ftp.rename(temporary, manifest)
    print(f"Deployment complete: ftp://{host}:{port}{remote_root}/")
    try:
        ftp.quit()
    except (EOFError, OSError):
        pass
PY
