# Rekordbox Kaitai Struct Parsers

Generated C++11 parsers for Pioneer Rekordbox `.pdb` and `.anlz` files.

## Upstream Source

* **Repository:** [Deep-Symmetry/crate-digger](https://github.com/Deep-Symmetry/crate-digger)
* **Commit:** `7c9d5358`
* **Files:** `rekordbox_pdb.ksy`, `rekordbox_anlz.ksy`
* **license:** EPL-2.0 OR MPL-2.0 OR LGPL-3.0-only

## Requirements

* **Compiler:** [Kaitai Struct Compiler v0.11](https://github.com/kaitai-io/kaitai_struct_compiler/releases)  
  *(Note: v2.0+ is incompatible due to breaking changes in legacy enum syntax.)*

## Updating & Regenerating C++ Files

Update `rekordbox_pdb.ksy` and `rekordbox_anlz.ksy` files from `src/main/kaitai/`
of the the upstream `crate-digger` repository and generated `.h` and `.cpp` files 
from new `.ksy` definitions:

```bash
ksc -t cpp_stl --cpp-standard 11 rekordbox_pdb.ksy
ksc -t cpp_stl --cpp-standard 11 rekordbox_anlz.ksy
```

