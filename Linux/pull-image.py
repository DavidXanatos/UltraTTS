"""Fetch a container image's root filesystem from a registry, without a container runtime.

usage: pull.py <registry-host> <repository> <tag> <arch> <destination-dir>
"""
import json, os, subprocess, sys, urllib.request

registry, repo, tag, arch, dest = sys.argv[1:6]

def get(url, headers, raw=False):
    request = urllib.request.Request(url, headers=headers)
    with urllib.request.urlopen(request, timeout=120) as response:
        return response if raw else json.load(response)

def token():
    # Anonymous pull token; Docker Hub and quay.io both hand them out.
    if registry == 'registry-1.docker.io':
        url = 'https://auth.docker.io/token?service=registry.docker.io&scope=repository:%s:pull' % repo
    else:
        url = 'https://%s/v2/auth?service=%s&scope=repository:%s:pull' % (registry, registry, repo)
    return get(url, {})['token']

auth = {'Authorization': 'Bearer ' + token()}
accept = ', '.join([
    'application/vnd.oci.image.index.v1+json',
    'application/vnd.docker.distribution.manifest.list.v2+json',
    'application/vnd.oci.image.manifest.v1+json',
    'application/vnd.docker.distribution.manifest.v2+json'])

base = 'https://%s/v2/%s' % (registry, repo)
manifest = get('%s/manifests/%s' % (base, tag), dict(auth, Accept=accept))
if 'manifests' in manifest:
    digest = [m['digest'] for m in manifest['manifests']
              if m['platform']['architecture'] == arch and m['platform']['os'] == 'linux'][0]
    manifest = get('%s/manifests/%s' % (base, digest), dict(auth, Accept=accept))

os.makedirs(dest, exist_ok=True)
for layer in manifest['layers']:
    print('layer %s (%d MB)' % (layer['digest'][:19], layer['size'] // (1024 * 1024)), flush=True)
    blob = os.path.join(dest, '.layer')
    with urllib.request.urlopen(urllib.request.Request('%s/blobs/%s' % (base, layer['digest']), headers=auth), timeout=600) as response, open(blob, 'wb') as out:
        while True:
            chunk = response.read(1 << 20)
            if not chunk:
                break
            out.write(chunk)
    subprocess.check_call(['tar', '-xf', blob, '-C', dest, '--no-same-owner', '--no-same-permissions',
                           '--exclude=dev/*', '--delay-directory-restore'])
    os.remove(blob)
