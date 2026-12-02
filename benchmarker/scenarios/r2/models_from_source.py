#!/usr/bin/env python3
# R2 の C++ ソース（node_registration.hpp と各ノードの providedPorts）から TreeNodesModel を作る。
#   ./models_from_source.py $R2_ROOT > models.xml
# 実ノードを登録したファクトリで BT::writeTreeNodesModelXML() を呼べるなら、そちらの方が確実
import glob, re, sys

root = sys.argv[1] + '/control/src/core/behavior_tree'
reg = open(root + '/include/behavior_tree_nodes/node_registration.hpp').read()
reg = re.sub(r'inline void registerTest\w+\(.*?\n\}', '', reg, flags=re.S)  # 試験用の差し替えは除く
names = re.findall(r'registerNodeType<(.+?)>\("(\w+)"\)', reg)

src = {f: open(f, errors='ignore').read()
       for f in glob.glob(root + '/include/**/*.hpp', recursive=True) + glob.glob(root + '/src/**/*.cpp', recursive=True)}
classes = {}
for t in src.values():
    for m in re.finditer(r'class\s+(\w+)\s*(?:final\s*)?:\s*public\s+([\w:<>, ]+?)\s*\{', t):
        nxt = re.search(r'\nclass\s+\w+', t[m.end():])
        body = t[m.end(): m.end() + nxt.start()] if nxt else t[m.end():]
        base, old = classes.get(m.group(1), (m.group(2).split('<')[0].split('::')[-1], ''))
        classes[m.group(1)] = (base, old + body)
    for m in re.finditer(r'(\w+)::providedPorts\s*\(\s*\)\s*\{(.*?)\n\}', t, re.S):
        base, old = classes.get(m.group(1), ('', ''))
        classes[m.group(1)] = (base, old + 'providedPorts()' + m.group(2))
port_re = re.compile(r'(Input|Output|Bidirectional)Port<\s*(.*?)\s*>\s*\(\s*"(\w+)"', re.S)

def ports(cls, seen=()):
    if cls not in classes or cls in seen:
        return []
    base, body = classes[cls]
    i = body.find('providedPorts')
    own = port_re.findall(body[i:i + 4000]) if i >= 0 else []
    inherited = ports(base, seen + (cls,)) if not own else []
    return [list(p) for p in own] + inherited

def resolve(c):
    m = re.match(r'(\w+)<(.+)>$', c)
    if not m:
        return ports(c.split('::')[-1])
    return [[d, (m.group(2) if t == 'T' else t.replace('std::vector<T>', f'std::vector<{m.group(2)}>')), n]
            for d, t, n in ports(m.group(1))]

esc = lambda s: s.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')
print('<root BTCPP_format="4">\n  <TreeNodesModel>')
for c, n in names:
    print(f'    <Action ID="{n}">')
    for d, t, p in resolve(c):
        t = 'int' if t == 'Rack::RackId' else t  # enum は BT.CPP では int として共有される
        tag = {'Input': 'input_port', 'Output': 'output_port', 'Bidirectional': 'inout_port'}[d]
        print(f'      <{tag} name="{p}" type="{esc(t)}"/>')
    print('    </Action>')
print('  </TreeNodesModel>\n</root>')
