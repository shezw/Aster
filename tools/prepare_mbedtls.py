#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Generate isolated PSA state adapters; never mutate the verified vendor tree."""
import hashlib
import json
from pathlib import Path
import re
import sys

source, output = map(Path, sys.argv[1:])
output.mkdir(parents=True, exist_ok=True)
manifest = {}

def replace(text, old, new):
    if text.count(old) != 1:
        raise SystemExit(f'Mbed TLS adaptation precondition failed: {old[:100]}')
    return text.replace(old, new)

for index, filename in enumerate(('psa_crypto.c', 'psa_crypto_slot_management.c')):
    path = source / 'tf-psa-crypto/core' / filename
    original = text = path.read_text()
    name = 'psa' if index == 0 else 'slots'
    if index == 0:
        text = replace(text, 'typedef struct {\n    uint8_t initialized;', 'typedef struct {\n    uint32_t interruptible_max_ops;\n    uint8_t initialized;')
        text = replace(text, 'static uint32_t psa_interruptible_max_ops = PSA_INTERRUPTIBLE_MAX_OPS_UNLIMITED;',
                       '#define psa_interruptible_max_ops (global_data.interruptible_max_ops)')
    text = replace(text, 'static psa_global_data_t global_data;',
                   f'#define global_data (*(psa_global_data_t *)aster_tls_global({index}))\n'
                   f'size_t aster_tls_{name}_state_size(void) {{ return sizeof(psa_global_data_t); }}')
    if index == 0:
        text += '\nvoid aster_tls_psa_state_init(void) { global_data.interruptible_max_ops = UINT32_MAX; }\n'
    (output / filename).write_text(text)
    manifest[str(path.relative_to(source))] = {'upstream': hashlib.sha256(original.encode()).hexdigest(), 'adapted': hashlib.sha256(text.encode()).hexdigest()}

# Replace the lazy, mutable group-ID cache with an equivalent const table.
path = source / 'tf-psa-crypto/drivers/builtin/src/ecp.c'
original = text = path.read_text()
curves = re.search(r'static const mbedtls_ecp_curve_info ecp_supported_curves\[\] =\n\{(.*?)\n\};', text, re.S).group(1)
ids = re.sub(r'\{\s*(MBEDTLS_ECP_DP_\w+),[^}]+\},', r'\1,', curves)
text = replace(text, 'static mbedtls_ecp_group_id ecp_supported_grp_id[ECP_NB_CURVES];',
               'static const mbedtls_ecp_group_id ecp_supported_grp_id[] = {\n' + ids + '\n};')
pattern = r'const mbedtls_ecp_group_id \*mbedtls_ecp_grp_id_list\(void\)\n\{.*?\n\}'
text, count = re.subn(pattern, 'const mbedtls_ecp_group_id *mbedtls_ecp_grp_id_list(void)\n{\n    return ecp_supported_grp_id;\n}', text, flags=re.S)
if count != 1:
    raise SystemExit('ecp group-list precondition failed')
(output / 'ecp.c').write_text(text)
manifest[str(path.relative_to(source))] = {'upstream': hashlib.sha256(original.encode()).hexdigest(), 'adapted': hashlib.sha256(text.encode()).hexdigest()}
# Keep certificate name verification for IP literals, but do not send IP SNI.
path = source / 'library/ssl_client.c'
original = text = path.read_text()
text = replace(text, '    if (ssl->hostname == NULL) {',
               '    if (ssl->hostname == NULL || !aster_tls_sni_name(ssl->hostname)) {')
(output / 'ssl_client.c').write_text(text)
manifest[str(path.relative_to(source))] = {'upstream': hashlib.sha256(original.encode()).hexdigest(), 'adapted': hashlib.sha256(text.encode()).hexdigest()}
# A supplied trust anchor may carry an old RSA self-signature; parsing its
# AlgorithmIdentifier does not require a SHA-1 implementation. Retain the
# vendor's peer signature policy and all checks on the actual certification path.
path = source / 'library/x509_oid.c'
original = path.read_text()
entry = '''    {
        OID_DESCRIPTOR(MBEDTLS_OID_PKCS1_SHA1,       "sha-1WithRSAEncryption",   "RSA with SHA1"),
        MBEDTLS_MD_SHA1,     MBEDTLS_PK_SIGALG_RSA_PKCS1V15,
    },'''
text = replace(original, '#if defined(PSA_WANT_ALG_SHA_1)\n' + entry + '\n#endif /* PSA_WANT_ALG_SHA_1 */', entry)
(output / 'x509_oid.c').write_text(text)
manifest[str(path.relative_to(source))] = {'upstream': hashlib.sha256(original.encode()).hexdigest(), 'adapted': hashlib.sha256(text.encode()).hexdigest()}
(output / 'adaptations.json').write_text(json.dumps(manifest, indent=2) + '\n')
