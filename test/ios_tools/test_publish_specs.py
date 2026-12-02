#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
"""Exercise immutable Specs publication against an actual local Git remote."""

import base64
import contextlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools' / 'ios_tools'))
import publish_specs as publisher


class SpecsPublicationTest(unittest.TestCase):
    token = 'test-secret-which-must-not-be-logged'
    repo_url = 'https://example.test/lynx-family/Specs.git'
    branch = 'release-specs'

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix='textra-specs-test-')
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        self.remote = self.root / 'remote.git'
        self.seed = self.root / 'seed'
        self.git('init', '--bare', '--initial-branch=' + self.branch, str(self.remote))
        self.git('clone', str(self.remote), str(self.seed))
        self.git('-C', str(self.seed), 'config', 'user.name', 'Specs tests')
        self.git('-C', str(self.seed), 'config', 'user.email', 'test@example.test')
        self.git('-C', str(self.seed), 'commit', '--allow-empty', '-m', 'Initial Specs')
        self.git('-C', str(self.seed), 'push', 'origin', self.branch)
        self.spec = {
            'name': 'LynxTextra', 'version': '1.0.1-alpha.1',
            'source': {'http': 'https://example.test/LynxTextra.zip', 'sha256': 'a' * 64},
            'vendored_frameworks': 'LynxTextra.xcframework',
        }
        self.input = self.root / 'input.json'
        self.input.write_text(json.dumps(self.spec))
        self.commands = []
        self.pod_pushes = 0
        self.git_pushes = 0
        self.publication_checkout = None
        self.git_configuration = ''
        self.push_hook = None
        self.pod_hook = None
        self.fail_fetch = False
        self.fail_pod = False

    @staticmethod
    def git(*args, env=None):
        result = subprocess.run(['git', *args], env=env, check=True, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        return result.stdout

    def environment(self):
        # Keep production URL validation and authentication active while Git's
        # native URL rewrite sends all network operations to a local bare remote.
        return {
            'GIT_CONFIG_COUNT': '1',
            'GIT_CONFIG_KEY_0': 'url.{}.insteadOf'.format(self.remote.as_uri()),
            'GIT_CONFIG_VALUE_0': self.repo_url,
            'GIT_CONFIG_NOSYSTEM': '1',
            'GIT_CONFIG_GLOBAL': os.devnull,
            publisher.TOKEN_ENV: self.token,
        }

    def execute(self, arguments, *, env, cwd=None):
        self.commands.append((arguments, dict(env)))
        if arguments[:5] == ['bundle', 'exec', 'pod', 'repo', 'add']:
            checkout = Path(env['CP_HOME_DIR']) / 'repos' / arguments[5]
            checkout.parent.mkdir(parents=True)
            self.publication_checkout = checkout
            return publisher.run_command(
                ['git', 'clone', arguments[6], str(checkout)], env=env)
        if arguments[:5] == ['bundle', 'exec', 'pod', 'repo', 'push']:
            self.pod_pushes += 1
            if self.fail_pod:
                raise publisher.CommandError('CocoaPods validation failed')
            self.assertIn('--local-only', arguments)
            self.assertIn('--allow-warnings', arguments)
            self.assertIn('--no-overwrite', arguments)
            self.assertFalse(any(arg.startswith('--skip') for arg in arguments))
            if self.pod_hook:
                self.pod_hook()
            # pod repo push pulls after validation, so another workflow may have
            # published the same version since the publisher's preflight fetch.
            self.git('-C', str(self.publication_checkout), 'pull', '--ff-only', env=env)
            self.git_configuration = (self.publication_checkout / '.git' / 'config').read_text()
            source = Path(arguments[6])
            spec = json.loads(source.read_text())
            name, version = publisher.spec_identity(spec)
            destination = self.publication_checkout / name / version / (name + '.podspec.json')
            if destination.exists() and '--no-overwrite' in arguments:
                raise publisher.CommandError('CocoaPods refuses an existing version')
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(source, destination)
            self.git('-C', str(self.publication_checkout), 'add', '.', env=env)
            self.git('-C', str(self.publication_checkout), 'commit', '-m', 'Publish spec', env=env)
            return ''
        if len(arguments) >= 4 and arguments[3] == 'fetch' and self.fail_fetch:
            raise publisher.CommandError('Fetch transport failed')
        if len(arguments) >= 4 and arguments[3] == 'push':
            self.git_pushes += 1
            if self.push_hook:
                return self.push_hook(arguments, env)
        return publisher.run_command(arguments, env=env, cwd=cwd)

    def publish(self, attempts=3):
        with mock.patch.dict(os.environ, self.environment(), clear=False):
            subject = publisher.SpecsPublisher(
                self.input, self.repo_url, token=self.token,
                attempts=attempts, runner=self.execute, sleep=lambda _: None)
            with contextlib.redirect_stdout(io.StringIO()) as output:
                subject.publish()
            return output.getvalue()

    def seed_spec(self, spec=None):
        spec = spec or self.spec
        destination = (self.seed / spec['name'] / spec['version']
                       / (spec['name'] + '.podspec.json'))
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_text(json.dumps(spec, sort_keys=True))
        self.git('-C', str(self.seed), 'add', '.')
        self.git('-C', str(self.seed), 'commit', '-m', 'Concurrent published spec')
        self.git('-C', str(self.seed), 'push', 'origin', self.branch)

    def test_publish_missing_version_to_remote_default_branch(self):
        output = self.publish()
        content = self.git('--git-dir=' + str(self.remote), 'show',
                           self.branch + ':LynxTextra/' + self.spec['version']
                           + '/LynxTextra.podspec.json')
        self.assertEqual(json.loads(content), self.spec)
        self.assertEqual(self.pod_pushes, 1)
        self.assertEqual(self.git_pushes, 1)
        self.assertIn('Published LynxTextra', output)
        self.assertFalse(self.publication_checkout.exists(), 'temporary checkout was not removed')
        self.assertNotIn(self.token, output)

    def test_existing_identical_json_is_idempotent_without_pod_push(self):
        self.seed_spec()
        self.assertIn('identical', self.publish())
        self.assertEqual(self.pod_pushes, 0)
        self.assertEqual(self.git_pushes, 0)

    def test_existing_different_json_fails_without_replacing_remote(self):
        different = dict(self.spec, summary='Another artifact with the same version')
        self.seed_spec(different)
        before = self.git('--git-dir=' + str(self.remote), 'rev-parse', self.branch)
        with self.assertRaisesRegex(publisher.PublishError, 'Refusing to overwrite'):
            self.publish()
        self.assertEqual(self.pod_pushes, 0)
        self.assertEqual(self.git('--git-dir=' + str(self.remote), 'rev-parse', self.branch), before)

    def test_fetch_failure_is_not_a_missing_version(self):
        self.fail_fetch = True
        with self.assertRaisesRegex(publisher.CommandError, 'Fetch transport failed'):
            self.publish()
        self.assertEqual(self.pod_pushes, 0)

    def test_retries_after_unrelated_concurrent_push(self):
        def push(arguments, env):
            if self.git_pushes == 1:
                (self.seed / 'unrelated.txt').write_text('Published by another workflow')
                self.git('-C', str(self.seed), 'add', '.')
                self.git('-C', str(self.seed), 'commit', '-m', 'Concurrent component')
                self.git('-C', str(self.seed), 'push', 'origin', self.branch)
            return publisher.run_command(arguments, env=env)
        self.push_hook = push
        self.publish()
        self.assertEqual(self.pod_pushes, 2)
        self.assertEqual(self.git_pushes, 2)
        self.assertEqual(self.git('--git-dir=' + str(self.remote), 'show',
                                  self.branch + ':unrelated.txt'),
                         'Published by another workflow')

    def test_accepts_push_accepted_before_client_failure(self):
        def push(arguments, env):
            publisher.run_command(arguments, env=env)
            raise publisher.CommandError('Connection closed after server accepted push')
        self.push_hook = push
        self.assertIn('confirmed published', self.publish())
        self.assertEqual(self.pod_pushes, 1)
        self.assertEqual(self.git_pushes, 1)

    def test_concurrent_same_version_is_compared_after_push_failure(self):
        def push(arguments, env):
            self.seed_spec(dict(self.spec, summary='Concurrent different content'))
            return publisher.run_command(arguments, env=env)
        self.push_hook = push
        with self.assertRaisesRegex(publisher.PublishError, 'Refusing to overwrite'):
            self.publish()
        self.assertEqual(self.pod_pushes, 1)

    def test_concurrent_version_during_pod_validation_cannot_be_overwritten(self):
        self.pod_hook = lambda: self.seed_spec(dict(self.spec, summary='Won the validation race'))
        with self.assertRaisesRegex(publisher.PublishError, 'Refusing to overwrite'):
            self.publish()
        content = self.git('--git-dir=' + str(self.remote), 'show',
                           self.branch + ':LynxTextra/' + self.spec['version']
                           + '/LynxTextra.podspec.json')
        self.assertEqual(json.loads(content)['summary'], 'Won the validation race')
        self.assertEqual(self.git_pushes, 0)

    def test_validation_failure_does_not_publish_and_stops_after_limit(self):
        self.fail_pod = True
        with self.assertRaisesRegex(publisher.CommandError, 'CocoaPods validation failed'):
            self.publish(attempts=2)
        self.assertEqual(self.pod_pushes, 2)
        self.assertEqual(self.git_pushes, 0)

    def test_auth_is_process_only_and_preserves_other_git_config(self):
        self.publish()
        for arguments, env in self.commands:
            self.assertNotIn(self.token, ' '.join(arguments))
            self.assertEqual(env['GIT_CONFIG_KEY_0'], self.environment()['GIT_CONFIG_KEY_0'])
            self.assertEqual(env['GIT_CONFIG_COUNT'], '2')
            self.assertEqual(env['GIT_CONFIG_KEY_1'], 'http.' + self.repo_url + '.extraheader')
        configs = [args for args, _ in self.commands if len(args) >= 4 and args[3] == 'config']
        self.assertFalse(any('extraheader' in ' '.join(args) for args in configs))
        encoded = base64.b64encode(('x-access-token:' + self.token).encode()).decode()
        self.assertNotIn(self.token, self.git_configuration)
        self.assertNotIn(encoded, self.git_configuration)

    def test_command_failure_redacts_plain_and_encoded_token(self):
        encoded = base64.b64encode(('x-access-token:' + self.token).encode()).decode()
        env = dict(os.environ, **{publisher.TOKEN_ENV: self.token,
                                'TEST_ERROR': self.token + ' ' + encoded})
        with self.assertRaises(publisher.CommandError) as caught:
            publisher.run_command(
                [sys.executable, '-c',
                 'import os,sys; print(os.environ["TEST_ERROR"]); sys.exit(1)'], env=env)
        self.assertNotIn(self.token, str(caught.exception))
        self.assertNotIn(encoded, str(caught.exception))
        self.assertIn('[REDACTED]', str(caught.exception))

    def test_invalid_inputs_are_rejected_before_commands(self):
        for repo_url in ('http://example.test/Specs.git',
                         'https://user:secret@example.test/Specs.git',
                         'https://example.test/Specs.git?token=secret'):
            with self.subTest(repo_url=repo_url), self.assertRaises(publisher.PublishError):
                publisher.SpecsPublisher(self.input, repo_url, token=self.token)
        for value in ('../LynxTextra', 'LynxTextra/Other'):
            invalid = dict(self.spec, name=value)
            self.input.write_text(json.dumps(invalid))
            with self.subTest(name=value), self.assertRaises(publisher.PublishError):
                publisher.SpecsPublisher(self.input, token=self.token)
        with self.assertRaises(publisher.PublishError):
            publisher.auth_environment(self.repo_url, '')

    def test_auth_disables_git_http_tracing(self):
        with mock.patch.dict(os.environ, {'GIT_TRACE_CURL': '1', 'GIT_CURL_VERBOSE': '1'}):
            env = publisher.auth_environment(self.repo_url, self.token)
        self.assertNotIn('GIT_TRACE_CURL', env)
        self.assertNotIn('GIT_CURL_VERBOSE', env)


if __name__ == '__main__':
    unittest.main()
