#include <gtest/gtest.h>

#include <Log/include/Log.h>
#include <Reflection/include/Reflection.h>
#include <Memory.h>

class MemoryEnvironment : public ::testing::Environment
{
public :
    void SetUp() override
    {
        Log::Init(1024, Log::Enum::eMode_Print, Log::Enum::eLevel_Type | Log::Enum::eLevel_Time);
        // Pool size in bytes, Purge time limit in milliseconds.
        Memory::Init(1024, 100);
    }

    void TearDown() override
    {
        Memory::Release();
    }
};

static ::testing::Environment* const s_memoryEnvironment = ::testing::AddGlobalTestEnvironment(new MemoryEnvironment);

class Monster
{
    GENERATE(Monster);

public :
    Monster() { s_count++; }
    ~Monster() { s_count--; }

    static inline int s_count = 0;
};

class alignas(64) CacheLine
{
    GENERATE(CacheLine);

public :
    int m_value = 0;
};

class Weapon
{
    GENERATE(Weapon);
};

class Potion
{
    GENERATE(Potion);
};

class IObject
{
    GENERATE(IObject);
};

class Object : public IObject
{
    GENERATE(Object);

public :
    Object() : m_Hp(0.f) { s_count++; }
    ~Object() { s_count--; }

    static inline int s_count = 0;

    PROPERTY(m_Weapon);
    Memory::ObjectPtr<Weapon> m_Weapon;

    PROPERTY(m_Hp);
    float m_Hp;

    PROPERTY(m_Potions);
    Memory::ObjectPtr<Potion[]> m_Potions;
};

// A sibling of the Object under the same parent (IObject). Reflection::Cast does not compile between
// types without an inheritance relation (e.g. Weapon), so a failing cast needs a sibling type.
class OtherObject : public IObject
{
    GENERATE(OtherObject);
};

class World
{
    GENERATE(World);

public :
    PROPERTY(m_Object);
    wtr::DynamicArray<Memory::ObjectPtr<Object>> m_Object;

    PROPERTY(m_Monster);
    wtr::HashMap<int, Memory::ObjectPtr<Monster>> m_Monster;
};

// Resource managed by the RefPtr (not the GC, atomic reference counting), the counter tells when it is destroyed.
class TrackedResource
{
public :
    explicit TrackedResource(int id)
        : m_id(id)
    {
        s_count++;
    }

    ~TrackedResource()
    {
        s_count--;
    }

    int GetId() const
    {
        return m_id;
    }

    static inline int s_count = 0;

private :
    int m_id;
};

// Purge can stop on its time limit, so one call may not finish the cycle.
static void CollectAll()
{
    for (size_t index = 0; index < 10; index++)
    {
        Memory::Collect();
    }
}

// The collected objects are counted, so every test starts without the leftovers of the earlier ones.
class GarbageCollectorTest : public ::testing::Test
{
protected :
    void SetUp() override
    {
        CollectAll();
        ASSERT_EQ(Object::s_count, 0);
        ASSERT_EQ(Monster::s_count, 0);
    }
};

TEST(ObjectPtr, MakeArray)
{
    Memory::ObjectPtr<Object> ptr = Memory::MakePtr<Object>();
    ASSERT_TRUE(ptr);

    ptr->m_Potions = Memory::MakeArray<Potion>(20);
    ASSERT_TRUE(ptr->m_Potions);

    for (size_t index = 0; index < 20; index++)
    {
        // operator[] does not check the range, so access only the allocated count (20).
        EXPECT_EQ(&ptr->m_Potions[index], &ptr->m_Potions[0] + index);
    }
}

TEST(ObjectPtr, Alignment)
{
    for (int count = 0; count < 16; count++)
    {
        auto single = Memory::MakePtr<CacheLine>();
        ASSERT_TRUE(single);
        EXPECT_EQ(reinterpret_cast<uintptr_t>(&(*single)) % alignof(CacheLine), 0u);

        auto array = Memory::MakeArray<CacheLine>(3);
        ASSERT_TRUE(array);
        EXPECT_EQ(reinterpret_cast<uintptr_t>(&array[0]) % alignof(CacheLine), 0u);
    }
}

TEST(Pool, HugeInitFails)
{
    Memory::Pool<char> pool;
    pool.Init(SIZE_MAX);
    EXPECT_EQ(pool.Acquire(), nullptr);

    Memory::Array<int> array;
    array.Init(SIZE_MAX / 2);
    EXPECT_EQ(array.Acquire(), nullptr);
}

// The chunk of the small type must keep the alignment of the accessor of the next chunk
TEST(Pool, ChunkKeepsAccessorAlignment)
{
    Memory::Pool<char> pool;
    pool.Init(1024);

    for (int count = 0; count < 4; count++)
    {
        EXPECT_EQ(reinterpret_cast<uintptr_t>(pool.Acquire()) % alignof(Memory::Accessor<char>), 0u);
    }
}

TEST(ObjectPtr, Upcast)
{
    Memory::ObjectPtr<Object> ptr = Memory::MakePtr<Object>();
    ASSERT_TRUE(ptr);

    Memory::ObjectPtr<IObject> object = ptr;
    Memory::ObjectPtr<const IObject> objectConst = ptr;
    const Memory::ObjectPtr<IObject> constObject = ptr;
    const Memory::ObjectPtr<const IObject> constObjectConst = ptr;

    EXPECT_TRUE(object);
    EXPECT_TRUE(objectConst);
    ASSERT_TRUE(constObject);
    EXPECT_TRUE(constObjectConst);
    EXPECT_EQ(&*constObject, &*ptr);

    // Compile error - the implicit cast from the parent to the child is not allowed.
    /*
    Memory::ObjectPtr<IObject> parent = ptr;
    Memory::ObjectPtr<Object> child = parent;
    */
}

TEST(ObjectPtr, Downcast)
{
    Memory::ObjectPtr<Object> ptr = Memory::MakePtr<Object>();
    ASSERT_TRUE(ptr);

    {
        const Memory::ObjectPtr<IObject> parent = ptr;
        const Memory::ObjectPtr<Object> child = Memory::Cast<Object>(parent);
        EXPECT_TRUE(child);
    }

    {
        Memory::ObjectPtr<const IObject> parent = ptr;
        Memory::ObjectPtr<const Object> child = Memory::Cast<const Object>(parent);
        EXPECT_TRUE(child);
    }

    {
        Memory::ObjectPtr<const IObject> parent = ptr;
        Memory::ObjectPtr<Object> child = Memory::ConstCast<Object>(parent);
        EXPECT_TRUE(child);
    }
}

TEST(ObjectPtr, CastToSiblingFails)
{
    Memory::ObjectPtr<Object> ptr = Memory::MakePtr<Object>();
    ASSERT_TRUE(ptr);

    // The real type (Object) is not the OtherObject, so the Cast must return an empty pointer.
    Memory::ObjectPtr<IObject> parent = ptr;
    Memory::ObjectPtr<OtherObject> wrongCast = Memory::Cast<OtherObject>(parent);
    EXPECT_FALSE(wrongCast);
}

static void FillWorld(World& world)
{
    world.m_Object.Resize(10);
    for (size_t index = 0; index < 10; index++)
    {
        world.m_Object[index] = Memory::MakePtr<Object>();
        ASSERT_TRUE(world.m_Object[index]) << "Index : " << index;
    }

    world.m_Monster.Reserve(100);
    for (int index = 0; index < 100; index++)
    {
        world.m_Monster[index] = Memory::MakePtr<Monster>();
        ASSERT_TRUE(world.m_Monster[index]) << "Index : " << index;
    }
}

TEST_F(GarbageCollectorTest, CollectsUnreachable)
{
    Memory::RootPtr<World> world = Memory::MakePtr<World>();
    ASSERT_TRUE(world);
    ASSERT_NO_FATAL_FAILURE(FillWorld(*world));

    Memory::ObjectPtr<World> gcworld = Memory::MakePtr<World>();
    ASSERT_TRUE(gcworld);
    ASSERT_NO_FATAL_FAILURE(FillWorld(*gcworld));
    ASSERT_EQ(Object::s_count, 20);
    ASSERT_EQ(Monster::s_count, 200);

    gcworld = nullptr;

    CollectAll();

    // The root keeps its 10 Objects and 100 Monsters, everything else must be destroyed.
    // The pointers do not tell, because a collected object does not reset them.
    EXPECT_EQ(Object::s_count, 10);
    EXPECT_EQ(Monster::s_count, 100);
}

TEST_F(GarbageCollectorTest, RootAssign)
{
    Memory::RootPtr<Object> object;
    object = Memory::MakePtr<Object>();

    Memory::RootPtr<Monster[]> monsters = Memory::MakeArray<Monster>(3);
    monsters = Memory::MakeArray<Monster>(5);

    CollectAll();
    EXPECT_EQ(Object::s_count, 1);
    EXPECT_EQ(Monster::s_count, 5);

    object = nullptr;

    CollectAll();
    EXPECT_EQ(Object::s_count, 0);
    EXPECT_EQ(Monster::s_count, 5);
}

TEST(RefPtr, RefCount)
{
    ASSERT_EQ(TrackedResource::s_count, 0);

    {
        Memory::RefPtr<TrackedResource> owner = Memory::MakeRef<TrackedResource>(1);
        ASSERT_TRUE(owner);
        EXPECT_EQ(owner->GetId(), 1);
        EXPECT_EQ(TrackedResource::s_count, 1);

        Memory::RefCounted* refData = owner.GetRefData();
        ASSERT_NE(refData, nullptr);
        EXPECT_EQ(refData->GetRefCount(), 1u);

        {
            Memory::RefPtr<TrackedResource> shared = owner;
            EXPECT_EQ(refData->GetRefCount(), 2u);
            EXPECT_EQ(shared.Get(), owner.Get());
        }
        EXPECT_EQ(refData->GetRefCount(), 1u);
        EXPECT_EQ(TrackedResource::s_count, 1);

        Memory::RefPtr<TrackedResource> moved = std::move(owner);
        EXPECT_FALSE(owner);
        ASSERT_TRUE(moved);
        EXPECT_EQ(moved->GetId(), 1);
        EXPECT_EQ(refData->GetRefCount(), 1u);
        EXPECT_EQ(TrackedResource::s_count, 1);
    }

    EXPECT_EQ(TrackedResource::s_count, 0);
}
