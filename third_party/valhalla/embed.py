"""embed.py OUT NAME=FILE...: files as arrays in a C++ header, NAME and NAME_len, without their first line.
embed.py OUT FILE.json...: Valhalla's locales, and its table of them. As its cmake/ValhallaBin2Header.cmake does."""
import pathlib, re, sys

out = ["#include <cstddef>", "#include <string>", "#include <unordered_map>"]
locales = []
for one in sys.argv[2:]:
    name, _, file = one.rpartition("=")
    path = pathlib.Path(file)
    data = path.read_bytes()
    if name:
        data = data.split(b"\n", 1)[1]
    else:
        name = re.sub(r"\W", "_", path.name).lower()
        locales.append(f'    {{"{path.stem}", {{{name}, {name} + {name}_len}}}},')
    out.append(f"const unsigned char {name}[] = {{{','.join(map(str, data))}}};\nconst size_t {name}_len = {len(data)};")
if locales:
    out += ["const std::unordered_map<std::string, std::string> locales_json = {", *locales, "};"]
pathlib.Path(sys.argv[1]).write_text("\n".join(out) + "\n")
