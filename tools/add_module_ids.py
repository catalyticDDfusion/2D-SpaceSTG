# -*- coding: utf-8 -*-
"""一次性数据迁移：给 data/modules/*.txt 补 id（= 文件名主干）。

v7 起模块定义的挂载引用键从 name 换成 id，id 同时就是定义文件名主干。
代码对缺 id 的旧文件有回落（ModuleRegistry::ensureLoaded 与 ModuleDefIO::fillIdentity
都回落到文件名主干），所以跑不跑这个脚本都不影响运行 —— 但显式写出 id 之后，
id 不再依赖文件名：将来重命名文件也不会改变定义的身份。
"""
import os

DIR = 'build/data/modules'


def has_id(lines):
    for ln in lines:
        s = ln.strip()
        if s.startswith('#'):
            continue
        if s.split('=', 1)[0].strip() == 'id':
            return True
    return False


def main():
    updated = 0
    for fn in sorted(os.listdir(DIR)):
        if not fn.endswith('.txt'):
            continue
        path = os.path.join(DIR, fn)
        stem = fn[:-4]
        lines = open(path, encoding='utf-8').read().splitlines()
        if has_id(lines):
            continue
        out, done = [], False
        for ln in lines:
            out.append(ln)
            if not done and ln.strip() == '[module]':
                out.append('id = "%s"' % stem)
                done = True
        if not done:
            print('SKIP (no [module] block): %s' % fn)
            continue
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join(out) + '\n')
        updated += 1
        print('id added: %s -> "%s"' % (fn, stem))
    print('updated:', updated)


main()
