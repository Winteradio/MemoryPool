# Memory & GC

A C++ library that allocates objects in per-type pools and collects objects that can no longer be reached from a root.

| | |
|---|---|
| **Period** | 2023 – 2026 |
| **Tech** | C++17, Reflection, CMake |
| **Result** | Mark traces circular references without looping, and Purge spreads destruction across calls when the time budget runs out. |
| **Details** | [Portfolio page](https://winteradio.github.io/en/memory.html) |

## Design

### Pools

- Each type has its own pools
- `GetPool` searches Dense, Moderate, then Sparse pools, so the busiest pools fill first
- Objects never move, because `ObjectPtr` stores the raw address

### Pointers

| Pointer | Role |
|---|---|
| `RootPtr` | Starting point of the collection |
| `ObjectPtr` | Handle that does not keep its target alive by itself |
| `RefPtr` | Separate reference counting with an atomic counter |

### Garbage Collection

1. **Prepare** clears the marks and pushes the roots onto a stack
2. **Mark** follows the registered properties with the stack, without recursion between objects
3. **Sweep** lists the unmarked objects
4. **Purge** destroys them within the time budget and resumes on the next call

All four stages run on the calling thread.

## Example

The collector reaches the weapon through the hero. The pool size is 1 MiB and the purge budget is 1 millisecond.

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

- Requires CMake 3.20 or later
- Tested on Windows (MSVC) and Linux (GCC 13, Clang 18)
- The first configure downloads googletest

```sh
git clone https://github.com/Winteradio/MemoryPool.git
cd MemoryPool
git submodule update --init
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```

Do not use `--recursive`. The build only uses the submodules at the top level.

The tests are in `demofile` and build as `Demo`.

| Option | Effect |
|---|---|
| `-DCMAKE_BUILD_TYPE=Release` | Release build on Linux |
| `-DMEMORY_DEMO_FILE=OFF` | Skip the tests and the googletest download |
| `-DLIBRARY_TYPE=STATIC` | Build a static library (default: `SHARED`) |

## Limits

- Other threads must stop changing objects during a collection ([#16](https://github.com/Winteradio/MemoryPool/issues/16))
- The collector cannot see pointer members without `PROPERTY`
- An `ObjectPtr` is not reset when its object is collected, so do not use one that no root can reach

## Related

| Repository | Relation |
|---|---|
| [Reflection](https://github.com/Winteradio/Reflection) | Supplies the properties that Mark follows |
| [Container](https://github.com/Winteradio/Container) | Supplies the arena and the traversal stack |
| [ECS](https://github.com/Winteradio/ECS-with-Scene-and-Node), [Game-Engine](https://github.com/Winteradio/Game-Engine) | Use the object handles |

## License

MIT
