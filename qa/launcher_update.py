"""Exercise the Mac or portable Linux updater against a private HTTPS release feed."""
import argparse
import hashlib
import os
from pathlib import Path
import plistlib
from http.server import BaseHTTPRequestHandler
import shutil
from socketserver import StreamRequestHandler, ThreadingTCPServer
import ssl
import subprocess
import sys
import tarfile
import tempfile
import threading

TITLE = 'Terra Diver Enhanced Edition'


def fixture_package(base, installed, latest):
    if sys.platform == 'darwin':
        name = 'Terra-Diver-Enhanced-Edition-Mac-Apple-Silicon.dmg'
        resources = base / 'install' / (TITLE + '.app') / 'Contents/Resources'
        contents = base / 'volume' / (TITLE + '.app') / 'Contents'
        (contents / 'Resources').mkdir(parents=True)
        (contents / 'MacOS').mkdir()
        (contents / 'Resources/VERSION').write_text(latest)
        shutil.copy('/usr/bin/true', contents / 'MacOS/TerraDiverSetup')
        info = dict(CFBundleExecutable='TerraDiverSetup', CFBundleIdentifier='local.terradiver.playtest',
                    CFBundlePackageType='APPL', CFBundleVersion=latest)
        (contents / 'Info.plist').write_bytes(plistlib.dumps(info))
        subprocess.run(['codesign', '--force', '--sign', '-', contents.parent], check=True)
        subprocess.run(['hdiutil', 'create', '-quiet', '-srcfolder', base / 'volume', '-format', 'UDZO', base / name],
                       check=True)
    else:
        name = 'Terra-Diver-Enhanced-Edition-Linux-x64.tar.gz'
        resources = base / 'install/app'
        payload = base / 'payload'
        payload.mkdir()
        (payload / 'VERSION').write_text(latest)
        shutil.copy('/usr/bin/true', payload / TITLE)
        with tarfile.open(base / name, 'w:gz') as archive:
            archive.add(payload, f'{TITLE}/app')
    resources.mkdir(parents=True)
    (resources / 'VERSION').write_text(installed)
    if sys.platform != 'darwin':
        (resources.parent / TITLE).symlink_to('app/' + TITLE)
    return resources, base / name


def exercise(driver, base):
    installed = (Path(__file__).resolve().parents[1] / 'setup/VERSION').read_text().strip()
    prefix, patch = installed.rsplit('.', 1)
    latest = f'{prefix}.{int(patch) + 1}'
    resources, package = fixture_package(base, installed, latest)
    profile = base / 'profile'
    profile.mkdir()
    save = profile / 'save.test'
    save.write_text('keep')
    imported = profile / 'stv' / 'media.test'
    imported.parent.mkdir()
    imported.write_text('imported')
    replay = profile / 'replays' / 'run.test'
    replay.parent.mkdir()
    replay.write_text('recorded')
    data = package.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    cert, key = base / 'ca.pem', base / 'ca.key'
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
                    '-subj', '/CN=shmupdev.com', '-addext', 'subjectAltName=DNS:shmupdev.com',
                    '-keyout', key, '-out', cert], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(cert, key)
    manifest_path = '/downloads/terra-diver-updates.txt'
    requests = []

    class ReleaseServer(BaseHTTPRequestHandler):
        def do_GET(self):
            requests.append(self.path)
            if self.path == manifest_path:
                if scenario == 'offline':
                    self.send_error(503)
                    return
                offer = installed if scenario == 'current' or (scenario == 'refresh' and requests.count(manifest_path) == 1) else latest
                body = f'{offer}\n{package.name} {len(data)} {digest}\n'.encode()
            elif self.path == f'/downloads/v{latest}/terra-diver-release-notes.txt' and scenario != 'no-notes':
                body = b'- New feature\n- New improvement\n'
            elif self.path == f'/downloads/v{latest}/{package.name}':
                body = bytes(len(data)) if scenario == 'corrupt' else data
            else:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *args):
            pass

    class LocalProxy(StreamRequestHandler):
        def handle(self):
            if self.rfile.readline().split()[:2] != [b'CONNECT', b'shmupdev.com:443']:
                return
            while self.rfile.readline().strip():
                pass
            self.wfile.write(b'HTTP/1.1 200 Connection established\r\n\r\n')
            try:
                with tls.wrap_socket(self.connection, server_side=True) as connection:
                    ReleaseServer(connection, self.client_address, self.server)
            except OSError:
                pass  # Cancelling a package download can close the socket before the response.

    with ThreadingTCPServer(('127.0.0.1', 0), LocalProxy) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        env = dict(os.environ, https_proxy=f'http://127.0.0.1:{server.server_address[1]}',
                   no_proxy='', NO_PROXY='', CURL_CA_BUNDLE=str(cert), SSL_CERT_FILE=str(cert))
        try:
            for scenario in ('offline', 'current', 'offer', 'no-notes', 'refresh', 'corrupt', 'install'):
                requests.clear()
                subprocess.run([driver, profile, resources, scenario], env=env, check=True, timeout=150)
                notes_path = f'/downloads/v{latest}/terra-diver-release-notes.txt'
                if scenario in ('offline', 'current'):
                    assert requests == [manifest_path], requests
                if scenario in ('offer', 'no-notes', 'refresh'):
                    assert requests == [manifest_path] * (2 if scenario == 'refresh' else 1) + [notes_path], requests
                assert (resources / 'VERSION').read_text().strip() == (latest if scenario == 'install' else installed)
                assert save.read_text() == 'keep' and imported.read_text() == 'imported' and replay.read_text() == 'recorded'
                assert not list(profile.glob('launcher-update-*'))
                print(f'{scenario} passed', flush=True)
        finally:
            server.shutdown()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('driver', type=Path, help='path to the terra_check_launcher_update executable')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temporary:
        exercise(args.driver.resolve(), Path(temporary))
