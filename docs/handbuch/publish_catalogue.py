#!/usr/bin/env python3
"""Publish the FX Studio listing on fx-base.dev.

The API key is read from FX_API_KEY and sent as the x-api-key header.
It is never printed. A 4xx response fails the process. A 429 is retried.
"""

import argparse
import json
import os
import re
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

API = "https://fx-base.dev/api"
USER_AGENT = "fx-studio-catalogue/0.0.4"
DEFAULT_DOWNLOAD = (
    "https://github.com/fbfeix/fx-studio/releases/latest/download/"
    "OBS-Studio-Ubuntu-24.04-x86_64.deb"
)


class ManifestError(Exception):
    pass


def parse_yaml(text):
    parser = _Yaml(text.splitlines())
    return parser.parse_map(0)


class _Yaml:
    def __init__(self, lines):
        self.lines = lines
        self.i = 0

    def parse_map(self, min_indent):
        result = {}
        while True:
            if not self._skip_noise():
                break
            raw = self.lines[self.i]
            indent = _indent(raw)
            text = raw.strip()
            if indent < min_indent or text.startswith("- "):
                break
            if ":" not in text:
                raise ManifestError(f"expected a key, saw {text!r}")
            self.i += 1
            key, _, rest = text.partition(":")
            result[key.strip()] = self._value(indent, rest.strip())
        return result

    def parse_list(self, indent):
        items = []
        while True:
            if not self._skip_noise():
                break
            raw = self.lines[self.i]
            if _indent(raw) != indent or not raw.strip().startswith("- "):
                break
            self.i += 1
            rest = raw.strip()[2:].strip()
            if rest == "":
                items.append(self._nested(indent))
                continue
            if ":" in rest and not _quoted(rest):
                key, _, val = rest.partition(":")
                item = {key.strip(): self._value(indent, val.strip())}
                item.update(self.parse_map(indent + 1))
                items.append(item)
                continue
            items.append(_scalar(rest))
        return items

    def _value(self, parent_indent, rest):
        if rest in {"|", ">", "|-", ">-"}:
            return self._block(parent_indent)
        if rest == "":
            return self._nested(parent_indent)
        return _scalar(rest)

    def _nested(self, parent_indent):
        if not self._skip_noise():
            return {}
        raw = self.lines[self.i]
        indent = _indent(raw)
        if indent <= parent_indent:
            return {}
        if raw.strip().startswith("- "):
            return self.parse_list(indent)
        return self.parse_map(indent)

    def _block(self, parent_indent):
        chunks = []
        while self.i < len(self.lines):
            raw = self.lines[self.i]
            if raw.strip() == "":
                chunks.append("")
                self.i += 1
                continue
            if _indent(raw) <= parent_indent:
                break
            chunks.append(raw)
            self.i += 1
        while chunks and chunks[0] == "":
            chunks.pop(0)
        while chunks and chunks[-1] == "":
            chunks.pop()
        if not chunks:
            return ""
        cut = min(_indent(chunk) for chunk in chunks if chunk != "")
        return "\n".join("" if chunk == "" else chunk[cut:] for chunk in chunks)

    def _skip_noise(self):
        while self.i < len(self.lines):
            stripped = self.lines[self.i].strip()
            if stripped and not stripped.startswith("#"):
                return True
            self.i += 1
        return False


def _indent(raw):
    return len(raw) - len(raw.lstrip(" "))


def _quoted(text):
    return (text.startswith('"') and text.endswith('"')) or (
        text.startswith("'") and text.endswith("'")
    )


def _scalar(text):
    if _quoted(text):
        return text[1:-1]
    if text == "true":
        return True
    if text == "false":
        return False
    if text in {"null", "~"}:
        return None
    return text


def describe(manifest_path, root):
    manifest_path = Path(manifest_path)
    root = Path(root)
    parsed = parse_yaml(manifest_path.read_text(encoding="utf-8"))
    product = parsed.get("product")
    if not isinstance(product, dict):
        raise ManifestError("fx-deploy.yaml has no product")
    screenshots = []
    for shot in product.get("screenshots") or []:
        relative = shot["path"]
        screenshots.append(
            {
                "path": str(root / relative),
                "label": shot.get("label") or Path(relative).stem,
                "roles": list(shot.get("roles") or []),
            }
        )
    agreements = []
    for item in product.get("agreements") or []:
        text = item.get("text") or ""
        if item.get("file"):
            text = (root / item["file"]).read_text(encoding="utf-8")
        agreements.append(
            {
                "name": item["name"],
                "slug": item["slug"],
                "text": text,
                "type": item["type"],
                "isActive": True,
            }
        )
    return {
        "slug": product["slug"],
        "title": product["title"],
        "shortDescription": product["shortDescription"],
        "longDescription": product["longDescription"],
        "type": product["type"],
        "repoLink": product.get("repoLink"),
        "documentationLink": product.get("documentationLink"),
        "isPublic": bool(product.get("isPublic", True)),
        "changelog": product.get("changelog") or "",
        "compatibilities": product.get("compatibilities") or [],
        "faq": product.get("faq") or [],
        "screenshots": screenshots,
        "agreements": agreements,
    }


def _shot_id(path, used):
    stem = Path(path).stem.lower()
    ident = re.sub(r"[^a-z0-9]+", "-", stem).strip("-") or "screenshot"
    base = ident
    number = 2
    while ident in used:
        ident = f"{base}-{number}"
        number += 1
    used.add(ident)
    return ident


def payload(described, version, file_download_url):
    version = str(version)
    if version.startswith("v"):
        version = version[1:]
    used = set()
    screenshots = []
    for shot in described["screenshots"]:
        item = {
            "id": _shot_id(shot["path"], used),
            "kind": "image",
            "url": shot.get("url") or "",
            "label": shot["label"],
        }
        if shot.get("roles"):
            item["roles"] = list(shot["roles"])
        screenshots.append(item)
    return {
        "slug": described["slug"],
        "title": described["title"],
        "shortDescription": str(described["shortDescription"]).strip(),
        "longDescription": str(described["longDescription"]).strip(),
        "type": described["type"],
        "repoLink": described.get("repoLink"),
        "documentationLink": described.get("documentationLink"),
        "isPublic": described.get("isPublic", True),
        "tagSlugs": [],
        "version": version,
        "changelog": str(described.get("changelog") or "").strip(),
        "agreements": [
            {
                "name": item["name"],
                "slug": item["slug"],
                "text": item["text"],
                "type": item["type"],
                "isActive": True,
            }
            for item in described["agreements"]
        ],
        "compatibilities": described.get("compatibilities") or [],
        "faq": described.get("faq") or [],
        "screenshots": screenshots,
        "fileDownloadUrl": file_download_url,
    }


SCOPE = "products:write products:publish"


def auth_mode(env):
    client_id = normalize_key(env.get("FXBASE_CLIENT_ID") or env.get("FX_CLIENT_ID") or "")
    client_secret = normalize_key(
        env.get("FXBASE_CLIENT_SECRET") or env.get("FX_CLIENT_SECRET") or ""
    )
    if client_id and client_secret:
        return "oauth"
    if normalize_key(env.get("FX_API_KEY") or ""):
        return "api-key"
    return ""


def token_request(client_id, client_secret):
    return {
        "grant_type": "client_credentials",
        "client_id": client_id,
        "client_secret": client_secret,
        "scope": SCOPE,
    }


def normalize_key(value):
    key = (value or "").replace("\ufeff", "").strip()
    if key.startswith("FX_API_KEY="):
        key = key.split("=", 1)[1].strip()
    if len(key) >= 2 and key[0] == key[-1] and key[0] in "\"'":
        key = key[1:-1].strip()
    return key


def _redact(text, secret):
    if secret and secret in text:
        return text.replace(secret, "[redacted]")
    return text


def _request(method, url, body, headers, secret, timeout=120):
    request = urllib.request.Request(url, data=body, headers=headers, method=method)
    delay = 2
    for attempt in range(6):
        try:
            with urllib.request.urlopen(request, timeout=timeout) as response:
                return response.status, response.read()
        except urllib.error.HTTPError as error:
            raw = error.read()
            if error.code == 429 and attempt < 5:
                time.sleep(delay)
                delay *= 2
                request = urllib.request.Request(
                    url, data=body, headers=headers, method=method
                )
                continue
            message = raw.decode("utf-8", errors="replace")
            print(
                f"catalogue request failed ({error.code}): {_redact(message, secret)}",
                file=sys.stderr,
            )
            raise SystemExit(1)
        except urllib.error.URLError as error:
            if attempt < 2:
                time.sleep(delay)
                delay *= 2
                continue
            print(f"catalogue request failed: {error.reason}", file=sys.stderr)
            raise SystemExit(1)
    raise SystemExit(1)


def _bearer(client_id, client_secret):
    status, raw = _request(
        "POST",
        API + "/oauth/token",
        json.dumps(token_request(client_id, client_secret)).encode("utf-8"),
        {
            "User-Agent": USER_AGENT,
            "Content-Type": "application/json",
            "Accept": "application/json",
        },
        client_secret,
    )
    if status < 200 or status >= 300:
        print(f"catalogue token request failed ({status})", file=sys.stderr)
        raise SystemExit(1)
    token = json.loads(raw.decode("utf-8")).get("access_token")
    if not token:
        print("catalogue token response has no access token", file=sys.stderr)
        raise SystemExit(1)
    return token


def resolve_auth(env):
    client_id = normalize_key(env.get("FXBASE_CLIENT_ID") or env.get("FX_CLIENT_ID") or "")
    client_secret = normalize_key(
        env.get("FXBASE_CLIENT_SECRET") or env.get("FX_CLIENT_SECRET") or ""
    )
    api_key = normalize_key(env.get("FX_API_KEY") or "")
    if client_id and client_secret:
        token = _bearer(client_id, client_secret)
        return {"Authorization": f"Bearer {token}"}, token
    if api_key:
        return {"x-api-key": api_key}, api_key
    print(
        "Set FXBASE_CLIENT_ID and FXBASE_CLIENT_SECRET, or FX_API_KEY",
        file=sys.stderr,
    )
    raise SystemExit(1)


def _upload(path, auth, secret):
    filename = Path(path).name
    data = Path(path).read_bytes()
    boundary = "fxstudio" + re.sub(r"[^a-z0-9]", "", os.urandom(8).hex())
    preamble = (
        f"--{boundary}\r\n"
        f'Content-Disposition: form-data; name="image"; filename="{filename}"\r\n'
        f"Content-Type: image/png\r\n\r\n"
    ).encode("utf-8")
    body = preamble + data + f"\r\n--{boundary}--\r\n".encode("utf-8")
    headers = {
        "User-Agent": USER_AGENT,
        "Content-Type": f"multipart/form-data; boundary={boundary}",
        "Accept": "application/json",
    }
    headers.update(auth)
    status, raw = _request(
        "POST",
        API + "/upload/product-image",
        body,
        headers,
        secret,
    )
    if status < 200 or status >= 300:
        print(f"catalogue upload failed ({status})", file=sys.stderr)
        raise SystemExit(1)
    uploaded = json.loads(raw.decode("utf-8"))
    url = uploaded.get("url")
    if not url:
        print("catalogue upload returned no url", file=sys.stderr)
        raise SystemExit(1)
    return url


def version_path(slug, version):
    version = str(version)
    if version.startswith("v"):
        version = version[1:]
    return f"/products/{slug}/versions/{version}"


def delete_version(slug, version, auth, secret):
    headers = {
        "User-Agent": USER_AGENT,
        "Accept": "application/json",
    }
    headers.update(auth)
    request = urllib.request.Request(
        API + version_path(slug, version),
        headers=headers,
        method="DELETE",
    )
    try:
        with urllib.request.urlopen(request, timeout=60) as response:
            response.read()
            return response.status
    except urllib.error.HTTPError as error:
        raw = error.read()
        if error.code == 404:
            return 404
        message = raw.decode("utf-8", errors="replace")
        print(
            f"catalogue request failed ({error.code}): {_redact(message, secret)}",
            file=sys.stderr,
        )
        raise SystemExit(1)


def publish(described, version, file_download_url, auth, secret, replace=False):
    for shot in described["screenshots"]:
        if not Path(shot["path"]).is_file():
            print(f"screenshot is missing: {shot['path']}", file=sys.stderr)
            raise SystemExit(1)
        shot["url"] = _upload(shot["path"], auth, secret)
    body = payload(described, version, file_download_url)
    if any(not shot["url"] for shot in body["screenshots"]):
        print("a screenshot has no url", file=sys.stderr)
        raise SystemExit(1)
    headers = {
        "User-Agent": USER_AGENT,
        "Content-Type": "application/json",
        "Accept": "application/json",
    }
    headers.update(auth)
    if replace:
        delete_version(body["slug"], body["version"], auth, secret)
    _request(
        "POST",
        f"{API}/products/{body['slug']}/push-version",
        json.dumps(body).encode("utf-8"),
        headers,
        secret,
    )
    print(f"published {body['slug']} {body['version']}")


def main(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--tag", default="0.0.4")
    parser.add_argument("--file-download-url", default=DEFAULT_DOWNLOAD)
    parser.add_argument("--replace", action="store_true")
    parser.add_argument("--config")
    args = parser.parse_args(argv)
    root = Path(__file__).resolve().parents[2]
    config = Path(args.config) if args.config else root / "fx-deploy.yaml"
    described = describe(config, root)
    if args.dry_run:
        body = payload(described, args.tag, args.file_download_url)
        sys.stdout.write(json.dumps(body, ensure_ascii=False, indent=2) + "\n")
        return 0
    auth, secret = resolve_auth(os.environ)
    publish(
        described,
        args.tag,
        args.file_download_url,
        auth,
        secret,
        replace=args.replace,
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
