#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
"""Publish an immutable binary Podspec to a Git Specs repository.

Run from the directory containing the CocoaPods Gemfile. The GitHub App token
is read from SPECS_REPO_GITHUB_APP_TOKEN and passed only through Git's process
configuration. CocoaPods repositories and Git commits live in a temporary home.
"""

import argparse
import base64
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time
from urllib.parse import urlsplit


DEFAULT_REPO_URL = 'https://github.com/lynx-family/Specs.git'
DEFAULT_REPO_NAME = 'lynx-specs'
TOKEN_ENV = 'SPECS_REPO_GITHUB_APP_TOKEN'


class PublishError(RuntimeError):
    pass


class CommandError(PublishError):
    pass


def redact(text, token):
    if not token:
        return text
    encoded = base64.b64encode(('x-access-token:' + token).encode()).decode()
    return text.replace(encoded, '[REDACTED]').replace(token, '[REDACTED]')


def run_command(arguments, *, env, cwd=None):
    result = subprocess.run(arguments, env=env, cwd=cwd, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    output = redact(result.stdout, env.get(TOKEN_ENV))
    if result.returncode:
        raise CommandError('{} failed (exit {}):\n{}'.format(
            ' '.join(map(str, arguments)), result.returncode, output))
    return output


def auth_environment(repo_url, token):
    parsed = urlsplit(repo_url)
    if (parsed.scheme != 'https' or not parsed.hostname or not parsed.path.strip('/')
            or parsed.username or parsed.password or parsed.query or parsed.fragment
            or any(char.isspace() for char in repo_url)):
        raise PublishError('Specs repository must be an HTTPS URL without credentials')
    if not token:
        raise PublishError('{} is required'.format(TOKEN_ENV))
    environment = os.environ.copy()
    # Git tracing can print HTTP authorization headers, even though they are not
    # present in command arguments or repository configuration.
    for key in list(environment):
        if key.startswith('GIT_TRACE') or key == 'GIT_CURL_VERBOSE':
            del environment[key]
    environment[TOKEN_ENV] = token
    environment['GIT_TERMINAL_PROMPT'] = '0'
    try:
        index = int(environment.get('GIT_CONFIG_COUNT', '0'))
    except ValueError as error:
        raise PublishError('GIT_CONFIG_COUNT must be an integer') from error
    if index < 0:
        raise PublishError('GIT_CONFIG_COUNT must not be negative')
    environment['GIT_CONFIG_COUNT'] = str(index + 1)
    environment['GIT_CONFIG_KEY_{}'.format(index)] = 'http.{}.extraheader'.format(repo_url)
    encoded = base64.b64encode(('x-access-token:' + token).encode()).decode()
    environment['GIT_CONFIG_VALUE_{}'.format(index)] = 'AUTHORIZATION: basic ' + encoded
    return environment


def canonical_spec(value):
    if not isinstance(value, dict):
        raise PublishError('Podspec must contain a JSON object')
    return json.dumps(value, sort_keys=True, separators=(',', ':'), ensure_ascii=False)


def spec_identity(spec):
    name = spec.get('name')
    version = spec.get('version')
    if not isinstance(name, str) or not re.fullmatch(r'[A-Za-z0-9_][A-Za-z0-9_.+-]*', name):
        raise PublishError('Podspec name is missing or invalid')
    if not isinstance(version, str) or not re.fullmatch(r'[0-9][A-Za-z0-9.+-]*', version):
        raise PublishError('Podspec version is missing or invalid')
    return name, version


class SpecsPublisher:
    def __init__(self, spec_path, repo_url=DEFAULT_REPO_URL,
                 repo_name=DEFAULT_REPO_NAME, token=None, *, attempts=3,
                 retry_delay=2, runner=run_command, sleep=time.sleep):
        if not re.fullmatch(r'[A-Za-z0-9_][A-Za-z0-9_.-]*', repo_name):
            raise PublishError('Invalid local CocoaPods repository name')
        if attempts < 1:
            raise PublishError('At least one publication attempt is required')
        self.spec_path = Path(spec_path).resolve()
        self.spec = json.loads(self.spec_path.read_text(encoding='utf8'))
        self.expected = canonical_spec(self.spec)
        self.name, self.version = spec_identity(self.spec)
        self.relative_path = '{0}/{1}/{0}.podspec.json'.format(self.name, self.version)
        self.environment = auth_environment(repo_url, token)
        self.repo_url = repo_url
        self.repo_name = repo_name
        self.attempts = attempts
        self.retry_delay = retry_delay
        self.runner = runner
        self.sleep = sleep
        self.repo_path = None

    def run(self, arguments):
        return self.runner(arguments, env=self.environment)

    def git(self, *arguments):
        return self.run(['git', '-C', str(self.repo_path), *arguments])

    def default_branch(self):
        listing = self.git('ls-remote', '--symref', 'origin', 'HEAD')
        refs = [line.split('\t')[0][5:] for line in listing.splitlines()
                if line.startswith('ref: refs/heads/') and line.endswith('\tHEAD')]
        if len(refs) != 1:
            raise PublishError('Specs repository HEAD must name one default branch')
        branch = refs[0]
        self.git('check-ref-format', branch)
        return branch

    def fetch(self, branch):
        # A failed fetch is an error, never evidence that a version is absent.
        self.git('fetch', '--quiet', 'origin', branch)

    def remote_matches(self):
        entry = self.git('ls-tree', '-z', 'FETCH_HEAD', '--', self.relative_path)
        if not entry:
            return False
        content = self.git('show', 'FETCH_HEAD:' + self.relative_path)
        try:
            actual = canonical_spec(json.loads(content))
        except (ValueError, PublishError) as error:
            raise PublishError('Remote Podspec is invalid: ' + self.relative_path) from error
        if actual != self.expected:
            raise PublishError('Refusing to overwrite different published content: '
                               + self.relative_path)
        return True

    def publish(self):
        with tempfile.TemporaryDirectory(prefix='textra-specs-') as directory:
            temporary = Path(directory)
            self.environment['CP_HOME_DIR'] = str(temporary / 'cocoapods')
            self.environment['CP_REPOS_DIR'] = str(temporary / 'cocoapods' / 'repos')
            self.repo_path = temporary / 'cocoapods' / 'repos' / self.repo_name
            # CocoaPods chooses the spec filename from its contents; stage a
            # predictable input even when the caller used another JSON filename.
            input_path = temporary / (self.name + '.podspec.json')
            input_path.write_text(json.dumps(self.spec, indent=2) + '\n', encoding='utf8')
            self.run(['bundle', 'exec', 'pod', 'repo', 'add', self.repo_name, self.repo_url])
            self.git('config', 'user.name', 'lynx.authors')
            self.git('config', 'user.email', 'lynx.authors@users.noreply.github.com')
            self.git('config', 'commit.gpgsign', 'false')
            branch = self.default_branch()
            for attempt in range(1, self.attempts + 1):
                self.fetch(branch)
                if self.remote_matches():
                    print('{} {} already published with identical content'.format(
                        self.name, self.version))
                    return
                # Only this invocation owns the temporary checkout. A new attempt
                # starts from the remote after another publisher wins a race.
                self.git('checkout', '--quiet', '-B', branch.removeprefix('refs/heads/'),
                         'FETCH_HEAD')
                self.git('clean', '-fd', '--quiet')
                print('Publishing {} {} (attempt {}/{})'.format(
                    self.name, self.version, attempt, self.attempts))
                try:
                    self.run(['bundle', 'exec', 'pod', 'repo', 'push', self.repo_name,
                              str(input_path), '--local-only', '--allow-warnings',
                              '--no-overwrite'])
                    local_path = self.repo_path / self.relative_path
                    if (not local_path.is_file()
                            or canonical_spec(json.loads(local_path.read_text())) != self.expected):
                        raise PublishError('CocoaPods did not prepare the expected Podspec')
                    self.git('push', 'origin', 'HEAD:' + branch)
                except CommandError:
                    # The server can accept a push before the client loses its
                    # connection; confirm remote content before deciding to retry.
                    self.fetch(branch)
                    if self.remote_matches():
                        print('{} {} confirmed published after command failure'.format(
                            self.name, self.version))
                        return
                    if attempt == self.attempts:
                        raise
                    print('Publication failed; synchronizing and retrying')
                    self.sleep(self.retry_delay * attempt)
                    continue
                self.fetch(branch)
                if not self.remote_matches():
                    raise PublishError('Push completed but the remote Podspec is missing')
                print('Published {} {} to {}'.format(self.name, self.version, self.repo_url))
                return


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--spec', type=Path, required=True,
                        help='Binary Podspec JSON generated by pod ipc spec')
    parser.add_argument('--repo-url', default=DEFAULT_REPO_URL)
    parser.add_argument('--repo-name', default=DEFAULT_REPO_NAME)
    args = parser.parse_args(argv)
    token = os.environ.get(TOKEN_ENV)
    try:
        SpecsPublisher(args.spec, args.repo_url, args.repo_name, token).publish()
    except (PublishError, ValueError, OSError) as error:
        print('Specs publication failed: ' + redact(str(error), token), file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
