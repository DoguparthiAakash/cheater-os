#!/usr/bin/env python3
"""Publish the dist/ release bundle as a GitHub Release.

Requires a GitHub token with `Contents: Read and write` (classic PAT `repo`)
in GH_TOKEN or GITHUB_TOKEN. The script can optionally push the current
master commit first with --push, verifies SHA256SUMS.txt, creates (or updates)
the release for the manifest tag, and uploads every file in dist/.

Use --dry-run to validate the bundle and print the plan without a token.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import subprocess
import sys
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
API = "https://api.github.com"
UPLOADS = "https://uploads.github.com"


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def git(root: Path, *args: str, check: bool = True) -> str:
    p = subprocess.run(
        ["git", "-C", str(root), *args],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    if check and p.returncode != 0:
        raise RuntimeError(f"git {' '.join(args)} failed: {p.stderr.strip()}")
    return p.stdout.strip()


def default_repo(root: Path) -> str:
    url = git(root, "remote", "get-url", "origin", check=False)
    if url.startswith("git@github.com:"):
        url = url[len("git@github.com:"):]
    elif "github.com/" in url:
        url = url.split("github.com/", 1)[1]
    if url.endswith(".git"):
        url = url[:-4]
    if url.count("/") != 1:
        raise RuntimeError(f"cannot derive GitHub repo from remote: {url!r}")
    return url


def verify_bundle(dist: Path) -> dict:
    manifest_path = dist / "release-manifest.json"
    sums_path = dist / "SHA256SUMS.txt"
    if not manifest_path.is_file() or not sums_path.is_file():
        raise RuntimeError(f"{dist} is not a release bundle; run scripts/package-release.py")
    manifest = json.loads(manifest_path.read_text())
    expected = {}
    for line in sums_path.read_text().splitlines():
        line = line.strip()
        if not line:
            continue
        digest, name = line.split("  ", 1)
        expected[name] = digest
    for name, digest in expected.items():
        p = dist / name
        if not p.is_file():
            raise RuntimeError(f"checksummed asset missing: {p}")
        if sha256_file(p) != digest:
            raise RuntimeError(f"checksum mismatch: {name}")
    if not (dist / "RELEASE_NOTES.md").is_file():
        raise RuntimeError("RELEASE_NOTES.md missing")
    return manifest


def api_request(method: str, url: str, token: str, payload: dict | None = None,
                raw: bytes | None = None) -> tuple[int, object]:
    headers = {
        "Accept": "application/vnd.github+json",
        "Authorization": f"Bearer {token}",
        "X-GitHub-Api-Version": "2022-11-28",
        "User-Agent": "cheater-os-release-script",
    }
    data = None
    if payload is not None:
        data = json.dumps(payload).encode()
        headers["Content-Type"] = "application/json"
    elif raw is not None:
        data = raw
        headers["Content-Type"] = "application/octet-stream"
    req = urllib.request.Request(url, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req, timeout=300) as r:
            body = r.read()
            return r.status, (json.loads(body) if body else None)
    except urllib.error.HTTPError as e:
        body = e.read().decode("utf-8", "replace")
        try:
            msg = json.loads(body).get("message", body)
        except Exception:
            msg = body
        return e.code, msg


def ensure_remote_commit(root: Path, repo: str, token: str, push: bool) -> str:
    head = git(root, "rev-parse", "HEAD")
    ls = subprocess.run(
        ["git", "-C", str(root), "ls-remote", "origin", "refs/heads/master"],
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
    )
    if ls.returncode != 0:
        raise RuntimeError(f"cannot read origin: {ls.stderr.strip()}")
    remote_sha = ls.stdout.split()[0] if ls.stdout.strip() else ""
    if remote_sha != head:
        if not push:
            raise RuntimeError(
                "origin/master is not at HEAD; run 'git push origin master' "
                "or pass --push with a token"
            )
        # Verify this is a fast-forward before pushing.
        is_ancestor = subprocess.run(
            ["git", "-C", str(root), "merge-base", "--is-ancestor", remote_sha, head],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        ) if remote_sha else None
        if is_ancestor is not None and is_ancestor.returncode != 0:
            raise RuntimeError("origin/master is not an ancestor of HEAD; refusing non-ff push")
        print(f"  pushing HEAD to {repo} master")
        p = subprocess.run(
            ["git", "-C", str(root), "-c",
             f"http.extraHeader=Authorization: Bearer {token}",
             "push", "origin", "HEAD:refs/heads/master"],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
        )
        if p.returncode != 0:
            err = (p.stderr or p.stdout).strip().replace(token, "<redacted>")
            raise RuntimeError(f"git push failed: {err}")
    return head


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--root", default=str(ROOT))
    ap.add_argument("--dist", default=None)
    ap.add_argument("--repo", default=None, help="owner/name (default: origin remote)")
    ap.add_argument("--tag", default=None, help="release tag (default: manifest tag)")
    ap.add_argument("--token", default=None,
                    help="GitHub token (default: $GH_TOKEN or $GITHUB_TOKEN)")
    ap.add_argument("--draft", action="store_true")
    ap.add_argument("--prerelease", action="store_true")
    ap.add_argument("--push", action="store_true",
                    help="push HEAD to origin master first if needed")
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()

    root = Path(args.root).resolve()
    dist = Path(args.dist).resolve() if args.dist else root / "dist"
    manifest = verify_bundle(dist)
    repo = args.repo or default_repo(root)
    tag = args.tag or manifest["tag"]
    name = f"Cheater OS {manifest['version']} ({manifest['arch']})"
    notes = (dist / "RELEASE_NOTES.md").read_text()

    # Upload every file in dist/ (manifest, checksums, notes, assets).
    files = sorted(p for p in dist.iterdir() if p.is_file())
    total = sum(p.stat().st_size for p in files)

    print(f"Repository: {repo}")
    print(f"Tag:        {tag}")
    print(f"Title:      {name}")
    print(f"Commit:     {manifest['commit']}")
    print(f"Assets:     {len(files)} files, {total} bytes")
    for p in files:
        print(f"  {p.name:<48} {p.stat().st_size:>12} bytes")

    token = args.token or os.environ.get("GH_TOKEN") or os.environ.get("GITHUB_TOKEN")
    if args.dry_run:
        if not token:
            print("Dry run only: no GH_TOKEN/GITHUB_TOKEN set; nothing uploaded.")
        else:
            print("Dry run only; token present, nothing uploaded.")
        return 0
    if not token:
        print(
            "error: no GitHub token. Set GH_TOKEN (or GITHUB_TOKEN) to a token "
            "with Contents: Read and write, then rerun this script.",
            file=sys.stderr,
        )
        return 2

    head = git(root, "rev-parse", "HEAD")
    if head != manifest["commit"]:
        print("warning: bundle commit differs from HEAD; using HEAD as release target",
              file=sys.stderr)
    commit = ensure_remote_commit(root, repo, token, args.push)

    # Create or update the release.
    status, rel = api_request("GET", f"{API}/repos/{repo}/releases/tags/{urllib.parse.quote(tag)}", token)
    payload = {
        "tag_name": tag,
        "target_commitish": commit,
        "name": name,
        "body": notes,
        "draft": bool(args.draft),
        "prerelease": bool(args.prerelease),
    }
    if status == 200 and isinstance(rel, dict):
        rel_id = rel["id"]
        status, rel = api_request(
            "PATCH", f"{API}/repos/{repo}/releases/{rel_id}", token,
            {k: payload[k] for k in ("name", "body", "draft", "prerelease")},
        )
        if status != 200:
            print(f"error: updating release failed ({status}): {rel}", file=sys.stderr)
            return 1
        print(f"Updated existing release {tag}")
    elif status == 404:
        status, rel = api_request("POST", f"{API}/repos/{repo}/releases", token, payload)
        if status != 201:
            print(f"error: creating release failed ({status}): {rel}", file=sys.stderr)
            return 1
        print(f"Created release {tag}")
    else:
        print(f"error: querying release failed ({status}): {rel}", file=sys.stderr)
        return 1

    rel_id = rel["id"]
    existing = {a["name"]: a for a in rel.get("assets", [])}
    for p in files:
        data = p.read_bytes()
        digest = "sha256:" + hashlib.sha256(data).hexdigest()
        old = existing.get(p.name)
        if old and old.get("state") == "uploaded" and old.get("size") == len(data) \
                and old.get("digest") == digest:
            print(f"  [skip] {p.name} already uploaded")
            continue
        if old:
            dstatus, dmsg = api_request(
                "DELETE", f"{API}/repos/{repo}/releases/assets/{old['id']}", token)
            if dstatus not in (204, 404):
                print(f"error: deleting old asset {p.name} failed ({dstatus}): {dmsg}",
                      file=sys.stderr)
                return 1
        print(f"  uploading {p.name} ({len(data)} bytes)")
        url = (f"{UPLOADS}/repos/{repo}/releases/{rel_id}/assets"
               f"?name={urllib.parse.quote(p.name)}")
        ustatus, asset = api_request("POST", url, token, raw=data)
        if ustatus != 201:
            print(f"error: uploading {p.name} failed ({ustatus}): {asset}", file=sys.stderr)
            return 1

    print(f"Release ready: {rel.get('html_url', tag)}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except RuntimeError as e:
        print(f"error: {e}", file=sys.stderr)
        raise SystemExit(1)
