# Aster | Offline certificate paths for TLS trust-anchor compatibility | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify independent offline paths through Aster's configured X.509 profile."""
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from loopback_tls import openssl

def paths(folder):
    for name in ('root','untrusted'):
        openssl('req','-x509','-sha1','-newkey','rsa:2048','-nodes','-days','2',
                '-subj','/CN=Aster '+name,'-addext','basicConstraints=critical,CA:TRUE',
                '-keyout',folder/(name+'.key'),'-out',folder/(name+'.pem'))
    for name,subject in [('issuer','Aster intermediate'),('leaf','reader.example')]:
        openssl('req','-new','-newkey','rsa:2048','-nodes','-subj','/CN='+subject,
                '-keyout',folder/(name+'.key'),'-out',folder/(name+'.csr'))
    (folder/'ca.ext').write_text('basicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign\n')
    (folder/'leaf.ext').write_text('basicConstraints=critical,CA:FALSE\nsubjectAltName=DNS:reader.example\nkeyUsage=critical,digitalSignature\n')
    def issue(subject,issuer,cert,ext,digest,serial):
        openssl('x509','-req','-in',folder/(subject+'.csr'),'-CA',folder/(issuer+'.pem'),
                '-CAkey',folder/(issuer+'.key'),'-set_serial',str(serial),'-days','1',
                '-extfile',folder/(ext+'.ext'),'-'+digest,'-out',folder/(cert+'.pem'))
    issue('issuer','root','issuer','ca','sha256',1)
    issue('issuer','root','weak-issuer','ca','sha1',2)
    issue('leaf','issuer','leaf','leaf','sha256',3)
    issue('leaf','issuer','weak-leaf','leaf','sha1',4)
    issue('leaf','untrusted','foreign','leaf','sha256',5)
    for case,cert,issuer in [('good','leaf','issuer'),('weak-peer','weak-leaf','issuer'),('weak-parent','leaf','weak-issuer')]:
        (folder/case).write_bytes((folder/(cert+'.pem')).read_bytes()+(folder/(issuer+'.pem')).read_bytes())

if __name__=='__main__':
    with TemporaryDirectory() as temp:
        folder=Path(temp);paths(folder)
        subprocess.run([sys.argv[1],*[folder/name for name in ('root.pem','good','weak-peer','weak-parent','foreign.pem')]],check=True)
