# -*- coding: utf-8 -*-
"""一次性数据迁移：舰船内联模块 → data/modules/*.txt 定义 + [mount] 挂载行。"""
import os, io

SHIPS = ['enemy_gunship', 'enemy_remake', 'playerRemake']
SRCDIR = 'build/data/ships'
OUTDIR = 'build/data/modules'
INSTANCE_KEYS = {'cx', 'cy', 'rotation', 'firingArcStart', 'firingArcEnd'}

# (ship, block index) -> 定义名（e/p + 来源舰船缩写）
DEFNAME = {
    ('enemy_gunship', 0): 'ciws_eEG',
    ('enemy_gunship', 1): 'tank_h2o',
    ('enemy_gunship', 2): 'engine_chem_eEG',
    ('enemy_gunship', 3): 'launcher_eEG',
    ('enemy_gunship', 4): 'mag_universal_eEG',
    ('enemy_gunship', 5): 'launcher_eEG',
    ('enemy_gunship', 6): 'nozzle_eEG',
    ('enemy_gunship', 7): 'ciws_light_eEG',
    ('enemy_gunship', 8): 'gun_heavy_eEG',
    ('enemy_gunship', 9): 'gun_heavy_eEG',
    ('enemy_gunship', 10): 'ciws_fixed_eEG',
    ('enemy_gunship', 11): 'ciws_fixed_eEG',
    ('enemy_remake', 0): 'ciws_eER',
    ('enemy_remake', 1): 'tank_h2o',
    ('enemy_remake', 2): 'engine_chem_eER',
    ('enemy_remake', 3): 'launcher_slow_eER',
    ('enemy_remake', 4): 'mag_universal_eER',
    ('enemy_remake', 5): 'launcher_fast_eER',
    ('enemy_remake', 6): 'nozzle_eEG',
    ('enemy_remake', 7): 'ciws_light_eER',
    ('playerRemake', 0): 'gun_main_pPR',
    ('playerRemake', 1): 'ciws_pPR',
    ('playerRemake', 2): 'ciws_pPR',
    ('playerRemake', 3): 'hull_crew_pPR',
    ('playerRemake', 4): 'tank_deut_pPR',
    ('playerRemake', 5): 'tank_h2o_pPR',
    ('playerRemake', 6): 'engine_fusion_pPR',
    ('playerRemake', 7): 'nozzle_pPR',
    ('playerRemake', 8): 'mag_interceptor_pPR',
    ('playerRemake', 9): 'launcher_pPR',
    ('playerRemake', 10): 'launcher_pPR',
}

CAND = {
    'mag_universal_eEG': ['N_ASV', 'KE_IV'],
    'mag_universal_eER': ['N_ASV', 'KE_IV'],
    'mag_interceptor_pPR': ['KE_IV', 'N_ASV'],
}


def parse(path):
    lines = open(path, encoding='utf-8').read().splitlines()
    top, layers, modules, tail = [], [], [], []
    cur = 'top'
    mod = None
    for ln in lines:
        s = ln.strip()
        if s.startswith('['):
            name = s[1:s.find(']')]
            if name in ('layer', 'layer.section'):
                cur = 'layers'; layers.append(ln)
            elif name == 'module':
                cur = 'modules'; mod = {'head': [], 'subs': [], 'sub': None}; modules.append(mod)
            elif name.startswith('module.'):
                mod['sub'] = name; mod['subs'].append([name, []])
            else:
                cur = 'tail'; tail.append(ln)
            continue
        if cur == 'top': top.append(ln)
        elif cur == 'layers': layers.append(ln)
        elif cur == 'modules':
            (mod['subs'][-1][1] if mod['sub'] else mod['head']).append(ln)
        else: tail.append(ln)
    return top, layers, modules, tail


def kv(lines):
    out = []
    for ln in lines:
        s = ln.strip()
        if not s or s.startswith('#'): continue
        k, v = s.split('=', 1)
        out.append((k.strip(), v.strip()))
    return out


def getv(lines, key, default=None):
    for k, v in kv(lines):
        if k == key: return v
    return default


def canonical(mod):
    head, subs = [], []
    for k, v in kv(mod['head']):
        if k in INSTANCE_KEYS or k == 'name': continue
        head.append((k, v))
    for name, body in mod['subs']:
        if name == 'module.magazine.slot': continue
        b = []
        for k, v in kv(body):
            if name in ('module.gun', 'module.ciws') and k in ('firingArcStart', 'firingArcEnd'): continue
            if name == 'module.tank' and k == 'capacity': continue
            b.append((k, v))
        subs.append((name, b))
    return head, subs


# ── 1. 去重收集定义 ──
# 内容一致 → 共用同一个定义名（DEFNAME 只提供默认名，内容撞车时以先见者为准）。
# 否则同一模块在多舰上会各写一份 eXX / pXX，产生内容重复的文件。
defs = {}
content_name = {}
for sh in SHIPS:
    top, layers, mods, tail = parse(os.path.join(SRCDIR, sh + '.txt'))
    for i, m in enumerate(mods):
        head, subs = canonical(m)
        dn = DEFNAME[(sh, i)]
        key = repr((head, subs))
        if key in content_name:
            dn = content_name[key]
        else:
            content_name[key] = dn
        if dn in defs:
            assert defs[dn] == (head, subs), 'conflict for %s: %s' % (dn, sh)
        else:
            defs[dn] = (head, subs)

os.makedirs(OUTDIR, exist_ok=True)
for dn in sorted(defs):
    head, subs = defs[dn]
    role = dict(head)['role']
    buf = io.StringIO()
    buf.write('# Space STG module definition (written by ModuleDefIO::save)\n')
    buf.write('version = 6\n')
    buf.write('[module]\n')
    buf.write('name = "%s"\n' % dn)
    for k, v in head:
        if role == 'Tank' and k in ('hw', 'hh'): continue   # 储罐长宽 = 实例参数
        buf.write('%s = %s\n' % (k, v))
    for name, body in subs:
        buf.write('[%s]\n' % name)
        for k, v in body:
            buf.write('%s = %s\n' % (k, v))
        if name == 'module.magazine':
            buf.write('candidates = %s\n' % ', '.join('"%s"' % c for c in CAND[dn]))
    with open(os.path.join(OUTDIR, dn + '.txt'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(buf.getvalue())

print('defs written:', len(defs))

# ── 2. 重写舰船文件 ──
for sh in SHIPS:
    path = os.path.join(SRCDIR, sh + '.txt')
    top, layers, mods, tail = parse(path)
    buf = io.StringIO()
    buf.write('# Space STG ship config (written by ShipConfigIO::save)\n')
    for ln in top:
        s = ln.strip()
        if s.startswith('version'): continue
        if s.startswith('#'): continue
        if not s: continue
        buf.write(ln + '\n')
    for ln in layers:
        buf.write(ln + '\n')
    for i, m in enumerate(mods):
        dn = DEFNAME[(sh, i)]
        role = getv(m['head'], 'role')
        buf.write('[mount]\n')
        buf.write('module = "%s"\n' % dn)
        buf.write('cx = %s\n' % getv(m['head'], 'cx', '0'))
        buf.write('cy = %s\n' % getv(m['head'], 'cy', '0'))
        buf.write('rotation = %s\n' % getv(m['head'], 'rotation', '0'))
        if role in ('Gun', 'Ciws'):
            sub = {}
            for name, b in m['subs']:
                if name == 'module.' + role.lower():
                    sub = dict(kv(b))
            buf.write('arcStart = %s\n' % sub.get('firingArcStart', '0'))
            buf.write('arcEnd = %s\n' % sub.get('firingArcEnd', '0'))
            nslots = sum(1 for name, b in m['subs'] if name == 'module.gun.slot') if role == 'Gun' else 1
            for _ in range(nslots):
                buf.write('[mount.slot]\nammo = -1\n')
        elif role == 'Tank':
            buf.write('hw = %s\n' % getv(m['head'], 'hw', '0'))
            buf.write('hh = %s\n' % getv(m['head'], 'hh', '0'))
        elif role == 'Magazine':
            for name, b in m['subs']:
                if name != 'module.magazine.slot': continue
                buf.write('[mount.slot]\n')
                buf.write('missile = %s\n' % getv(b, 'missile'))
                buf.write('count = %s\n' % getv(b, 'count', '0'))
                buf.write('navGain = 0.5\n')
                buf.write('fuze = Contact\n')
    for ln in tail:
        s = ln.strip()
        if not s: continue
        buf.write(ln + '\n')
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(buf.getvalue())
    print('ship rewritten:', sh)
