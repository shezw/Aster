# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare host cleanup with its measured empty instance, not an ABI byte size."""
def closed_memory_matches(output):
    rows=[line for line in output.splitlines() if line.startswith('status=')]
    if len(rows)!=1:return False
    values=dict(token.split('=',1) for token in rows[0].split() if '=' in token)
    try:
        return (int(values['instance_bytes'])>0 and values['closed_live']==values['instance_bytes']
                and int(values['closed_blocks'])==1)
    except (KeyError,ValueError):
        return False
