# Aster | A S T E R | 2026-11-20
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Short-lived loopback TLS identity shared by desktop integration tests."""
import subprocess

def openssl(*args):
    subprocess.run(['openssl',*map(str,args)],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)

def certificate_pair(folder):
    openssl('req','-x509','-newkey','rsa:2048','-nodes','-keyout',folder/'ca.key','-out',folder/'ca.pem',
            '-days','2','-subj','/CN=Aster loopback test CA','-addext','basicConstraints=critical,CA:TRUE')
    openssl('req','-new','-newkey','ec','-pkeyopt','ec_paramgen_curve:prime256v1','-pkeyopt','ec_param_enc:named_curve',
            '-nodes','-keyout',folder/'server.key','-out',folder/'server.csr','-subj','/CN=localhost')
    (folder/'ext').write_text('subjectAltName=IP:127.0.0.1\nbasicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\n')
    openssl('x509','-req','-in',folder/'server.csr','-CA',folder/'ca.pem','-CAkey',folder/'ca.key','-CAcreateserial',
            '-out',folder/'server.pem','-days','1','-extfile',folder/'ext')
