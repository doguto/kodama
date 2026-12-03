#!/usr/bin/env python3
# R2 の C++ ソース（node_registration.hpp と各ノードの providedPorts）から TreeNodesModel を作る。
#   ./models_from_source.py $R2_ROOT > models.xml
# 実ノードを登録したファクトリで BT::writeTreeNodesModelXML() を呼べるなら、そちらの方が確実
import glob
import re
import sys

root = sys.argv[1] + '/control/src/core/behavior_tree'

registration = open(root + '/include/behavior_tree_nodes/node_registration.hpp').read()
# 試験用の差し替えは除く
registration = re.sub(r'inline void registerTest\w+\(.*?\n\}', '', registration, flags=re.S)
names = re.findall(r'registerNodeType<(.+?)>\("(\w+)"\)', registration)

source_files = (
    glob.glob(root + '/include/**/*.hpp', recursive=True)
    + glob.glob(root + '/src/**/*.cpp', recursive=True)
)
sources = {file: open(file, errors='ignore').read() for file in source_files}

classes = {}
for text in sources.values():
    for match in re.finditer(r'class\s+(\w+)\s*(?:final\s*)?:\s*public\s+([\w:<>, ]+?)\s*\{', text):
        next_class = re.search(r'\nclass\s+\w+', text[match.end():])
        body = text[match.end(): match.end() + next_class.start()] if next_class else text[match.end():]
        base, old = classes.get(match.group(1), (match.group(2).split('<')[0].split('::')[-1], ''))
        classes[match.group(1)] = (base, old + body)

    for match in re.finditer(r'(\w+)::providedPorts\s*\(\s*\)\s*\{(.*?)\n\}', text, re.S):
        base, old = classes.get(match.group(1), ('', ''))
        classes[match.group(1)] = (base, old + 'providedPorts()' + match.group(2))

port_pattern = re.compile(r'(Input|Output|Bidirectional)Port<\s*(.*?)\s*>\s*\(\s*"(\w+)"', re.S)


def ports(class_name, seen=()):
    if class_name not in classes or class_name in seen:
        return []

    base, body = classes[class_name]
    begin = body.find('providedPorts')
    own = port_pattern.findall(body[begin:begin + 4000]) if begin >= 0 else []
    inherited = ports(base, seen + (class_name,)) if not own else []

    return [list(port) for port in own] + inherited


def resolve(class_name):
    match = re.match(r'(\w+)<(.+)>$', class_name)
    if not match:
        return ports(class_name.split('::')[-1])

    argument = match.group(2)

    def substitute(type_name):
        if type_name == 'T':
            return argument
        return type_name.replace('std::vector<T>', f'std::vector<{argument}>')

    return [
        [direction, substitute(type_name), port_name]
        for direction, type_name, port_name in ports(match.group(1))
    ]


def escape(text):
    return text.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')


print('<root BTCPP_format="4">\n  <TreeNodesModel>')

for class_name, node_name in names:
    print(f'    <Action ID="{node_name}">')

    for direction, type_name, port_name in resolve(class_name):
        # enum は BT.CPP では int として共有される
        type_name = 'int' if type_name == 'Rack::RackId' else type_name
        tag = {'Input': 'input_port', 'Output': 'output_port', 'Bidirectional': 'inout_port'}[direction]
        print(f'      <{tag} name="{port_name}" type="{escape(type_name)}"/>')

    print('    </Action>')

print('  </TreeNodesModel>\n</root>')
