# Memory & GC

A C++ library that allocates objects in per-type pools and collects objects that can no longer be reached from a root.

| | |
|---|---|
| **Period** | 2023 – 2026 |
| **Tech** | C++17, Reflection, CMake |
| **Result** | Mark traces circular references without looping, and Purge spreads destruction across calls when the time budget runs out. |
| **Details** | [Portfolio page](https://winteradio.github.io/en/memory.html) |

## Design

- **Pool selection.** `GetPool` searches Dense, Moderate, then Sparse pools to fill the busiest pools first. Objects stay in place because `ObjectPtr` stores raw addresses.
- **Ownership.** A `RootPtr` registers a starting point for collection. An `ObjectPtr` is a handle that does not root its target. For separate reference counting, `RefPtr` uses an atomic counter.
- **Prepare and Mark.** Prepare clears marks and pushes roots onto a stack. Mark uses the stack to follow registered properties depth first without recursive calls between objects.
- **Sweep and Purge.** Sweep lists unmarked objects for destruction. Only Purge checks the time budget, so unfinished destruction can resume on the next call. All four stages run on the calling thread.

## Example

With the static build, the collector reaches the weapon through the hero. The pool size is 1 MiB and the purge budget is 1 millisecond.

```cpp
#include <Memory/include/Memory.h>

class Weapon
{
	GENERATE(Weapon);
};

class Hero
{
	GENERATE(Hero);
public :
	PROPERTY(m_weapon);
	Memory::ObjectPtr<Weapon> m_weapon;
};

int main()
{
	Memory::Init(1024 * 1024, 1);
	Memory::RootPtr<Hero> hero = Memory::MakePtr<Hero>();
	hero->m_weapon = Memory::MakePtr<Weapon>();
	Memory::Collect(); // The hero keeps the weapon alive.
	hero->m_weapon = Memory::ObjectPtr<Weapon>();
	Memory::Collect(); // The collector reclaims the weapon.
}
```

## Build

Tested on Windows with MSVC in Release mode. Use CMake 3.20 or later. **Build statically to use garbage collection.**

```sh
git clone --recursive https://github.com/Winteradio/MemoryPool.git
cd MemoryPool
cmake -S . -B build -DLIBRARY_TYPE=STATIC
cmake --build build --config Release
```

The build includes `build/Release/Demo.exe` by default.

## Limits

- In the default Windows shared build, each DLL has its own `TypeInfo` for the same type. Address comparisons fail, so Mark misses member pointers and the collector reclaims live children.
- Other threads must stop changing objects during collection ([#16](https://github.com/Winteradio/MemoryPool/issues/16)).
- The collector cannot see pointer members without `PROPERTY`.
- Construct a `RootPtr` from the object. Assignment to an existing `RootPtr` does not register it as a root.

## Related

[Reflection](https://github.com/Winteradio/Reflection) supplies the properties that Mark follows. [Container](https://github.com/Winteradio/Container) supplies the traversal stack.

## License

MIT
