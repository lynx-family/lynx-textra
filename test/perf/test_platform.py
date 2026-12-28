#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
import json
import hashlib
import plistlib
import runpy
import tempfile
import unittest
import urllib.error
from pathlib import Path
from unittest import mock

import android_emulator
import app_adapter
import fetch_fonts
import run_platform


class PlatformTest(unittest.TestCase):
    def test_windows_ci_dependency_profile_preserves_every_used_pin(self):
        source = Path(__file__).resolve().parents[2]
        with mock.patch('os.getcwd',return_value=str(source)), \
             mock.patch('platform.system',return_value='Windows'), \
             mock.patch('platform.machine',return_value='AMD64'):
            full = runpy.run_path(str(source/'DEPS'))['deps']
            profile = runpy.run_path(str(source/'hab.ci/DEPS.windows-ci'))['deps']
        self.assertEqual(set(profile), set(full)-{'buildtools/cmake'})
        for name in profile:
            self.assertEqual(profile[name], full[name], name)
        self.assertFalse(any(name == 'third_party/skity' or
                             name.startswith('third_party/skity/') for name in profile))

    def test_ios_uses_available_device_type_for_owned_simulator(self):
        devices = {'runtime-ios': [dict(udid='existing',name='iPhone 17',
                                       deviceTypeIdentifier='type-iphone')]}
        runtimes = dict(runtimes=[dict(isAvailable=True,name='iOS 26',
                                      identifier='runtime-ios',version='26.0')])
        with mock.patch('run_platform.execute',side_effect=[json.dumps(dict(devices=devices)),
                          json.dumps(runtimes),'created-udid']) as execute:
            self.assertEqual(run_platform.ios_simulator(None),('created-udid',True))
            self.assertEqual(execute.call_args.args[0][-2:],['type-iphone','runtime-ios'])

    def test_ios_rejects_unavailable_explicit_simulator(self):
        with mock.patch('run_platform.execute',return_value=json.dumps(dict(devices={}))):
            with self.assertRaises(ValueError): run_platform.ios_simulator('missing')

    def test_ios_app_adopts_scenes_and_retains_metadata(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            executable,metadata = root/'perf_host',root/'metadata.json'
            executable.write_bytes(b'fake executable');metadata.write_text('{"revision":"pinned"}')
            with mock.patch('run_platform.subprocess.run'):
                archive = run_platform.ios_app(executable,metadata,'test.perf',root/'Perf.app')
            self.assertTrue(archive.is_file())
            info = plistlib.loads((root/'Perf.app/Info.plist').read_bytes())
            self.assertEqual(info['CFBundleIdentifier'],'test.perf')
            self.assertIn('UIApplicationSceneManifest',info)
            self.assertEqual((root/'Perf.app/metadata.json').read_bytes(),metadata.read_bytes())

    def test_ios_pair_shares_identity_but_runs_distinct_hosts(self):
        with tempfile.TemporaryDirectory() as temp, mock.patch('run_platform.subprocess.run') as run:
            root = Path(temp)
            identities = []
            for version in ('baseline', 'candidate'):
                binary = root / version
                binary.write_bytes(version.encode())
                metadata = root / (version + '.json')
                metadata.write_text(json.dumps(dict(revision=version)))
                app = root / (version + '.app')
                cmd, files = run_platform.ios_server('device', binary, metadata, app)
                info = plistlib.loads((app / 'Info.plist').read_bytes())
                identities.append(info['CFBundleIdentifier'])
                host = app / 'perf_host'
                self.assertEqual(cmd, ['xcrun', 'simctl', 'spawn', 'device', str(host), '--server'])
                self.assertEqual(host.read_bytes(), binary.read_bytes())
                self.assertEqual((app / 'metadata.json').read_bytes(), metadata.read_bytes())
                self.assertIn(host, files)
                self.assertIn(app / 'metadata.json', files)
            self.assertEqual(identities[0], identities[1])
            self.assertEqual([c.args[0][0] for c in run.call_args_list], ['codesign', 'codesign'])

    def test_adb_commands_cannot_consume_protocol_stdin(self):
        with mock.patch('app_adapter.subprocess.run') as run:
            app_adapter.call(['adb','shell','getprop'])
            self.assertEqual(run.call_args.kwargs['stdin'],app_adapter.subprocess.DEVNULL)
            app_adapter.call(['adb','shell','cat'],input=b'request')
            self.assertNotIn('stdin',run.call_args.kwargs)

    def test_ios_cold_launch_has_separate_control_timeout(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            documents = root/'Documents'
            documents.mkdir()
            response = dict(request_id='current')
            # A stale previous response must be removed before launching.
            (documents/'response.json').write_text('{"request_id":"stale"}')
            def call(argv, **kwargs):
                if argv[2] == 'get_app_container':
                    return str(root)
                self.assertEqual(argv[2], 'launch')
                self.assertEqual(kwargs['timeout'], 30)
                self.assertFalse((documents/'response.json').exists())
                self.assertEqual(json.loads((documents/'request.json').read_text()), response)
                (documents/'response.json').write_text(json.dumps(response))
            with mock.patch('app_adapter.call', side_effect=call) as command:
                self.assertEqual(app_adapter.ios('device','package',response,1),response)
                self.assertEqual(command.call_count, 2)

    def test_ios_launch_timeout_fails_without_retry(self):
        with tempfile.TemporaryDirectory() as temp:
            failure = app_adapter.subprocess.TimeoutExpired(['simctl','launch'], 30)
            with mock.patch('app_adapter.call', side_effect=[temp, failure]) as command:
                with self.assertRaises(app_adapter.subprocess.TimeoutExpired):
                    app_adapter.ios('device','package',dict(request_id='current'),1)
                self.assertEqual(command.call_count, 2)

    def test_transient_font_errors_use_pinned_contents_api(self):
        revision = 'a' * 40
        url = f'https://raw.githubusercontent.com/google/fonts/{revision}/a%20b.ttf'
        response = mock.Mock()
        response.read.return_value = b'font'
        for code in (408, 429, 500, 502, 504):
            error = urllib.error.HTTPError(url, code, 'temporary', {}, mock.Mock())
            with self.subTest(code=code), mock.patch(
                    'fetch_fonts.urllib.request.urlopen', side_effect=[error, response]) as request:
                self.assertEqual(fetch_fonts._download(url, revision), b'font')
                fallback = request.call_args[0][0]
                self.assertEqual(fallback.full_url,
                                 'https://api.github.com/repos/google/fonts/contents/'
                                 f'a%20b.ttf?ref={revision}')
                self.assertEqual(fallback.get_header('Accept'),
                                 'application/vnd.github.raw+json')

    def test_font_download_does_not_mask_missing_files_or_redirect_other_hosts(self):
        revision = 'a' * 40
        for host, code in [('raw.githubusercontent.com', 404), ('example.test', 503)]:
            url = f'https://{host}/google/fonts/{revision}/font.ttf'
            error = urllib.error.HTTPError(url, code, 'failed', {}, None)
            with self.subTest(host=host), mock.patch(
                    'fetch_fonts.urllib.request.urlopen', side_effect=error) as request:
                with self.assertRaises(urllib.error.HTTPError):
                    fetch_fonts._download(url, revision)
                request.assert_called_once()

    def test_font_lock_validates_download_and_cache(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp);manifest=root/'lock.json';data=b'font data';pin='a'*40
            lock=dict(schema=1,source_commit=pin,fonts=[dict(name='font.ttf',
                url='https://example.test/'+pin+'/font.ttf',
                sha256=hashlib.sha256(data).hexdigest())])
            manifest.write_text(json.dumps(lock))
            with mock.patch('fetch_fonts.urllib.request.urlopen') as request:
                request.return_value.read.return_value=data
                paths=fetch_fonts.fetch(root/'fonts',manifest)
                self.assertEqual(paths[0].read_bytes(),data)
                request.reset_mock();fetch_fonts.fetch(root/'fonts',manifest)
                request.assert_not_called()
                paths[0].write_bytes(b'changed')
                request.return_value.read.return_value=b'wrong download'
                with self.assertRaises(ValueError):fetch_fonts.fetch(root/'fonts',manifest)

    def test_font_cdn_failure_preserves_revision_and_checksum(self):
        commit = 'a' * 40
        url = f'https://raw.githubusercontent.com/google/fonts/{commit}/ofl/font.ttf'
        data = b'font'
        item = dict(name='font.ttf', url=url, sha256=hashlib.sha256(data).hexdigest())
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            manifest = root / 'lock.json'
            manifest.write_text(json.dumps(dict(schema=1, source_commit=commit, fonts=[item])))
            for payload in (b'wrong', data):
                error = urllib.error.HTTPError(url, 503, 'busy', {}, mock.Mock())
                response = mock.Mock()
                response.read.return_value = payload
                with mock.patch('fetch_fonts.urllib.request.urlopen',
                                side_effect=[error, response]) as request:
                    if payload == data:
                        paths = fetch_fonts.fetch(root, manifest)
                        self.assertEqual(paths[0].read_bytes(), data)
                    else:
                        with self.assertRaisesRegex(ValueError, 'checksum mismatch'):
                            fetch_fonts.fetch(root, manifest)
                        self.assertFalse((root / 'font.ttf').exists())
                    fallback = request.call_args.args[0]
                    self.assertEqual(fallback.full_url,
                                     'https://api.github.com/repos/google/fonts/contents/'
                                     f'ofl/font.ttf?ref={commit}')
                    self.assertEqual(fallback.get_header('Accept'),
                                     'application/vnd.github.raw+json')

    def test_android_waits_for_response_and_preserves_remote_exit_code(self):
        response = dict(request_id='request')
        results = [mock.Mock(returncode=1,stdout=b''),
                   mock.Mock(returncode=0,stdout=b''),
                   mock.Mock(returncode=0,stdout=json.dumps(response).encode())]
        with mock.patch('app_adapter.call'), mock.patch('app_adapter.time.sleep'), \
             mock.patch('app_adapter.subprocess.run',side_effect=results) as run:
            self.assertEqual(app_adapter.android('adb','device','package',response,5),response)
            self.assertEqual(run.call_count,3)
            self.assertEqual(run.call_args.args[0][3:5],['shell','-T'])

    def test_android_selects_available_even_port(self):
        port = android_emulator.choose_port()
        self.assertEqual(port%2,0)
        self.assertGreaterEqual(port,5554)
        self.assertLess(port,5680)


if __name__=='__main__':
    unittest.main()
