#include <gtest/gtest.h>
////////////////////////////////////////////////////////////////////////////////
#include <eco/lockfree/queue.hpp>
#include <eco/lockfree/cachepool.hpp>


////////////////////////////////////////////////////////////////////////////////
class Freelist : public ::testing::Test
{
private:
    public:
    // 20 times with 1M object
    //static const int TNUM = 20;
    //static const int DNUM = 1 * 1024 * 1024;
    //static const int UNUM = 1 * 1024;

public:
    template<uint32_t size, uint32_t batch, typename freelist_t>
    inline void test(freelist_t& fl)
    {
        ASSERT_EQ(fl.size(),  size);
        ASSERT_EQ(fl.batch(), batch);
        
        // alloc
        int* intv[batch];
        for (uint32_t i = 0; i < fl.batch(); i++)
        {
            intv[i] = fl.template alloc<int>();
            *intv[i] = (i + 1);
        }
        // dealloc
        fl.dealloc(intv[0]);
        ASSERT_EQ(fl.alloc(), intv[0]);
        fl.dealloc(intv[1]);
        ASSERT_EQ(fl.alloc(), intv[1]);
        
        for (uint32_t i = 0; i < fl.batch(); i++)
        {
            fl.dealloc(intv[i]);
        }
        for (uint32_t i = 0; i < fl.batch(); i++)
        {
            ASSERT_EQ(fl.alloc(), intv[fl.batch() - i - 1]);
        }
    }
};


////////////////////////////////////////////////////////////////////////////////
TEST_F(Freelist, heap_mode_ptr)
{
    eco::lockfree::freepolicy policy;
    eco::lockfree::cachepool  pool;
    ASSERT_TRUE(pool.init(policy));
    ASSERT_TRUE(pool.ready());

    // same freelist: ptr constructor
    typedef eco::lockfree::freelist<> freelist_t;
    freelist_t::ptr int4_1 = pool.make_freelist<>(8, 32);
    ASSERT_TRUE(!int4_1->local_mode());
    ASSERT_EQ(int4_1.refc(), 1u);
    freelist_t::ptr int4_2 = int4_1;
    ASSERT_EQ(int4_1.refc(), 2u);
    ASSERT_EQ(int4_2.refc(), 2u);
    ASSERT_EQ(int4_2.get(), int4_1.get());
    freelist_t::ptr int4_3 = std::move(int4_1);
    ASSERT_EQ(int4_2.refc(), 2u);
    ASSERT_EQ(int4_3.refc(), 2u);
    ASSERT_EQ(nullptr, int4_1.get());
    ASSERT_EQ(int4_2.get(), int4_3.get());
    int4_2.reset();
    ASSERT_EQ(int4_3.refc(), 1u);
    ASSERT_EQ(int4_2.get(), nullptr);
    // same freelist: ptr asign
    int4_2 = int4_3;
    ASSERT_EQ(int4_2.refc(), 2u);
    ASSERT_EQ(int4_3.refc(), 2u);
    ASSERT_EQ(int4_2.get(), int4_3.get());
    int4_1 = std::move(int4_3);
    ASSERT_EQ(int4_1.refc(), 2u);
    ASSERT_EQ(int4_2.refc(), 2u);
    ASSERT_EQ(int4_1.get(), int4_2.get());
    int4_3 = *int4_1;
    ASSERT_EQ(int4_1.refc(), 3u);
    ASSERT_EQ(int4_2.refc(), 3u);
    ASSERT_EQ(int4_3.refc(), 3u);
    ASSERT_EQ(int4_1.get(), int4_2.get());
    ASSERT_EQ(int4_1.get(), int4_3.get());
    int4_1.reset();
    int4_2.reset();
    ASSERT_EQ(int4_1.get(), nullptr);
    ASSERT_EQ(int4_2.get(), nullptr);
    ASSERT_EQ(int4_3.refc(), 1u);

    // diff freelist: ptr asign
    freelist_t::ptr int8_1 = pool.make_freelist<>(8, 32);
    freelist_t::ptr int8_2 = int8_1;
    int4_1 = int8_1;
    ASSERT_EQ(int4_1.refc(), 3u);
    ASSERT_EQ(int8_1.refc(), 3u);
    ASSERT_EQ(int8_2.refc(), 3u);
    ASSERT_EQ(int4_1.get(), int8_1.get());
    ASSERT_EQ(int4_1.get(), int8_2.get());
    int4_2 = *int8_1;
    ASSERT_EQ(int4_1.refc(), 4u);
    ASSERT_EQ(int4_2.refc(), 4u);
    ASSERT_EQ(int8_1.refc(), 4u);
    ASSERT_EQ(int8_2.refc(), 4u);
    ASSERT_EQ(int4_1.get(), int8_1.get());
    ASSERT_EQ(int4_1.get(), int8_2.get());
    ASSERT_EQ(int4_1.get(), int4_2.get());
    int4_3 = std::move(int8_2);
    ASSERT_EQ(int8_2.get(), nullptr);
    ASSERT_EQ(int4_1.refc(), 4u);
    ASSERT_EQ(int4_2.refc(), 4u);
    ASSERT_EQ(int4_3.refc(), 4u);
    ASSERT_EQ(int8_1.refc(), 4u);
    ASSERT_EQ(int8_1.get(), int4_1.get());
    ASSERT_EQ(int8_1.get(), int4_2.get());
    ASSERT_EQ(int8_1.get(), int4_3.get());
    int4_1.reset();
    int4_2.reset();
    int4_3.reset();
    ASSERT_EQ(int8_1.refc(), 1u);
    int8_1.reset();
    ASSERT_EQ(int8_1.get(), nullptr);
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(Freelist, local_mode_test)
{
    eco::lockfree::freepolicy policy;
    eco::lockfree::cachepool  pool(policy);
    ASSERT_TRUE(pool.ready());

    // freelist: local mode
    eco::lockfree::freelist<> int8(pool, 8, 512);
    ASSERT_TRUE(int8.local_mode());
    test<8, 512>(int8);
    // 2page
    eco::lockfree::freelist<> int16(pool, 16, 512);
    ASSERT_TRUE(int16.local_mode());
    test<16, 512>(int16);
}
TEST_F(Freelist, heap_mode_test)
{
    eco::lockfree::freepolicy policy;
    eco::lockfree::cachepool  pool;
    ASSERT_TRUE(pool.init(policy));
    ASSERT_TRUE(pool.ready());

    // freelist: local mode
    typedef eco::lockfree::freelist<> freelist_t;
    freelist_t::ptr int8 = pool.make_freelist(8, 512);
    ASSERT_TRUE(!int8->local_mode());
    test<8, 512>(*int8);
    freelist_t::ptr int16 = pool.make_freelist(16, 512);
    ASSERT_TRUE(!int16->local_mode());
    test<16, 512>(*int16);
}
