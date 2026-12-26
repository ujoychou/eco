/*******************************************************************************
@ name
    perf_freelist.cpp

@ function
    Performance comparison of eco::lockfree::freelist and malloc/free: a single
    thread, some threads, and producers with consumers.

--------------------------------------------------------------------------------
@ [2026-12-26] ujoy split from test_freelist.cpp.

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <gtest/gtest.h>
#include <eco/lockfree/queue.hpp>
#include <eco/lockfree/cachepool.hpp>
#include <eco/test/timer.hpp>
#include <eco/sync/waitset.h>
#include <thread>


////////////////////////////////////////////////////////////////////////////////
class perf_freelist : public ::testing::Test
{
public:
    static const int SIZE = 40 * 1024 * 1024;

public:
    template<typename freelist_t>
    struct alloc_fl
    {
    public:
        inline alloc_fl(freelist_t& fl) : m_fl(fl) {}
        inline void* alloc()   { return m_fl.alloc(); }
        inline void  dealloc(void* obj)     { m_fl.dealloc(obj); }
        freelist_t& m_fl;
    };
    struct alloc_os
    {
    public:
        inline alloc_os(uint32_t size) : m_size(size) {}
        inline void* alloc()   { return malloc(m_size); }
        inline void  dealloc(void* obj)     { free(obj); }
        uint32_t m_size;
    };

    class perf
    {
    public:
        uint32_t m_size  = 0;

        struct datas
        {
            inline datas()  {}
            inline ~datas() { free(data); }

            inline datas(uint32_t batch) 
            {
                data = (int**)(malloc(sizeof(int*) * batch));
            }
            inline void reset(uint32_t batch)
            {
                free(data);
                data = (int**)(malloc(sizeof(int*) * batch));
            }
            int**  data = 0;
        };
        
        struct thread
        {
            int64_t cost = 0;
            datas   data;
            std::thread thread;
        };

        

        inline perf(uint32_t size) : m_size(size)
        {}

        template<typename alloc_t>
        inline void test_sync(alloc_t& a, int** vec, int times, int units)
        {
            for (int i = 0; i < times; i++)
            {
                for (int j = 0; j < units; j++)
                {
                    vec[j] = static_cast<int*>(a.alloc());
                    *vec[j] = i - j;
                }
                for (int j = 0; j < units; j++)
                {
                    *vec[j] = i + j;
                    a.dealloc(vec[j]);
                }
            }
        }

        template<typename alloc_t>
        inline int64_t test_sync(alloc_t&& a, int times, int units)
        {
            datas data(units);
            eco::test::timer timer;
            test_sync(a, data.data, times, units);
            return timer.timeup();
        }
   
        template<typename alloc_t>
        inline int64_t test_mpc(alloc_t&& a, int times, int units, int threads)
        {
            int64_t ms_cost = 0;
            std::unique_ptr<thread[]> worker(new thread[threads]);
            for (int i = 0; i < threads; i++)
            {
                thread& tmp = worker[i];
                tmp.data.reset(units);
                tmp.thread = std::thread([=, &a, &tmp]() {
                    eco::test::timer timer;
                    test_sync(a, tmp.data.data, times, units);
                    tmp.cost = timer.timeup();
                    tmp.cost = tmp.cost;
                });
            }

            for (int i = 0; i < threads; i++)
            {
                worker[i].thread.join();
                ms_cost += worker[i].cost;
            }
            return ms_cost;
        }

    public:
        struct thread_spsc
        {
            int64_t cost_p = 0;
            int64_t cost_c = 0;
            std::unique_ptr<eco::lockfree::fifo_mpmc> datas;
            std::thread thread_p;
            std::thread thread_c;

            inline void set_capacity(uint32_t capacity)
            {
                datas.reset(new eco::lockfree::fifo_mpmc(capacity));
            }
        };

        template<typename alloc_t>
        inline int64_t test_spsc(alloc_t&& a, int times, int units, int threads)
        {
            int64_t ms_cost = 0;
            std::unique_ptr<thread_spsc[]> worker(new thread_spsc[threads]);
            for (int i = 0; i < threads; i++)
            {
                thread_spsc& tmp = worker[i];
                tmp.set_capacity(units * threads * 2);

                // producer thread
                tmp.thread_p = std::thread([=, &a, &tmp]()
                {
                    eco::test::timer timer;
                    for (int i = 0; i < times; i++)
                    {
                        for (int j = 0; j < units; j++)
                        {
                            int* obj = static_cast<int*>(a.alloc());
                            *obj = i - j;
                            while (!tmp.datas->push_back(obj)) {}
                        }
                    }
                    tmp.cost_p = timer.timeup();
                });

                // consumer thread
                tmp.thread_c = std::thread([=, &a, &tmp]()
                {
                    eco::test::timer timer;
                    for (int i = 0; i < times; i++)
                    {
                        for (int j = 0; j < units; j++)
                        {
                            int* obj = NULL;
                            while ((obj = tmp.datas->pop_front<int>()) == NULL) {}
                            *obj = i - j;
                            a.dealloc(obj);
                        }
                    }
                    tmp.cost_c = timer.timeup();
                });
            }

            for (int i = 0; i < threads; i++)
            {
                worker[i].thread_c.join();
                worker[i].thread_p.join();
                ms_cost += worker[i].cost_p;
                ms_cost += worker[i].cost_c;
            }
            return ms_cost;
        }
    };  
};


////////////////////////////////////////////////////////////////////////////////
class perf_mpmc
{
public:
    enum
    {
        SIZE        = 8192,
        FLAG_IDL    = 0,
        FLAG_USE    = 1
    };

    std::atomic<int*> m_datas[SIZE];
    std::atomic<int>  m_flags[SIZE];
    std::atomic<int>  m_running;
    eco::waitset      m_waitset;

    struct thread_mpmc
    {
        std::thread thread;
        uint64_t alloc = 0;
        uint64_t frees = 0;
        uint32_t index = 0;
    };

    inline perf_mpmc()
    {
        for (uint32_t i = 0; i < SIZE; i++)
        {
            m_datas[i].store(nullptr);
            m_flags[i].store(FLAG_IDL);
        }
        m_running = 1;
    }

    template<typename alloc_t>
    inline void clear(alloc_t& a)
    {
        for (uint32_t i = 0; i < SIZE; i++)
        {
            int* obj = m_datas[i];
            if (obj != NULL)
            {
                a.dealloc(obj);
            }
            m_datas[i].store(nullptr);
            m_flags[i].store(FLAG_IDL);
        }
    }

    inline int* pick(uint32_t& idx)
    {
        while (true)
        {
            int flag_old = m_flags[idx].load();
            if (flag_old == FLAG_IDL)
            {
                if (m_flags[idx].compare_exchange_weak(flag_old, FLAG_USE))
                {
                    break;
                }
            }
            idx = (idx + 1) & (SIZE - 1);
        }
        int* obj = m_datas[idx];
        if (obj != NULL)
        {
            m_datas[idx] = NULL;
            m_flags[idx] = FLAG_IDL;
        }
        return obj;
    }

    inline void set(uint32_t idx, int* obj)
    {
        m_datas[idx] = obj;
        m_flags[idx] = FLAG_IDL;
    }

    template<typename alloc_t>
    inline std::pair<uint64_t, uint64_t> test(alloc_t&& a, int secs, int threads)
    {
        m_running = true;
        std::unique_ptr<thread_mpmc[]> worker(new thread_mpmc[threads]);
        uint32_t units = SIZE / threads;
        for (int i = 0; i < threads; i++)
        {
            worker[i].alloc = 0;
            worker[i].frees = 0;
            worker[i].index = i * units;
        }
        
        for (int i = 0; i < threads; i++)
        {
            thread_mpmc& tmp = worker[i];
            tmp.thread = std::thread([=, &a, &tmp]()
            {
                while (m_running)
                {
                    int* obj = this->pick(tmp.index);
                    if (obj == NULL)
                    {
                        obj  = static_cast<int*>(a.alloc());
                        *obj = tmp.index;
                        this->set(tmp.index, obj);
                        tmp.alloc++;
                    }
                    else
                    {
                        a.dealloc(obj);
                        tmp.frees++;
                    }
                    tmp.index++;
                }
            });
        }
        m_waitset.timed_wait(secs * 1000);
        m_running = false;

        std::pair<uint64_t, uint64_t> result(0, 0);
        for (int i = 0; i < threads; i++)
        {
            worker[i].thread.join();
            result.first  += worker[i].alloc;
            result.second += worker[i].frees;
        }
        this->clear(a);
        return result;
    }
};


////////////////////////////////////////////////////////////////////////////////
TEST_F(perf_freelist, none)
{
    typedef eco::lockfree::freelist<eco::lockfree::stack> freelist_t;
    eco::lockfree::freepolicy policy;
    policy.memory_size(SIZE * 2);
    eco::lockfree::cachepool  pool(policy);
    ASSERT_TRUE(pool.ready());
    freelist_t fl(pool, 144, 32);
    uint32_t TIMES = 20000;
    uint32_t UNITS = 1024;

    // [main thread]
    perf test(fl.size());
    int64_t ms_fl = test.test_sync(alloc_fl(fl), TIMES, UNITS);
    int64_t ms_os = test.test_sync(alloc_os(fl.size()), TIMES, UNITS);
    printf("[MT] freelist=%ld os=%ld %2f\n",  ms_fl, ms_os, double(ms_fl) / ms_os);
    
    // [1 thread]
    ms_os = test.test_mpc(alloc_os(fl.size()), TIMES, UNITS, 1);
    ms_fl = test.test_mpc(alloc_fl(fl), TIMES, UNITS, 1);
    printf("[T1] freelist=%ld os=%ld %2f\n",  ms_fl, ms_os, double(ms_fl) / ms_os);

    // [1 thread]
    perf_mpmc perf_mpmc;
    auto rc_fl = perf_mpmc.test(alloc_fl(fl), 2, 1);
    auto rc_os = perf_mpmc.test(alloc_os(fl.size()), 2, 1);
    printf("[MC] freelist=%ld,%ld os=%ld,%ld %2f\n", 
        rc_fl.first, rc_fl.second, rc_os.first, rc_os.second,
        double(rc_os.first + rc_os.second) / (rc_fl.first + rc_fl.second));
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(perf_freelist, sc)
{
    typedef eco::lockfree::freelist<eco::lockfree::stack_sc> freelist_t;
    eco::lockfree::freepolicy policy;
    policy.memory_size(SIZE * 2);
    eco::lockfree::cachepool  pool(policy);
    ASSERT_TRUE(pool.ready());
    freelist_t fl(pool, 144, 32);
    uint32_t TIMES = 20000;
    uint32_t UNITS = 1024;

    // [main thread]
    perf test(fl.size());
    int64_t ms_fl = test.test_sync(alloc_fl(fl), TIMES, UNITS);
    int64_t ms_os = test.test_sync(alloc_os(fl.size()), TIMES, UNITS);
    printf("[MT] freelist=%ld os=%ld %2f\n",  ms_fl, ms_os, double(ms_fl) / ms_os);
    
    // [1 thread]
    ms_os = test.test_mpc(alloc_os(fl.size()), TIMES, UNITS, 1);
    ms_fl = test.test_mpc(alloc_fl(fl), TIMES, UNITS, 1);
    printf("[T1] freelist=%ld os=%ld %2f\n",  ms_fl, ms_os, double(ms_fl) / ms_os);

    // [1 spsc]
    ms_fl = test.test_spsc(alloc_fl(fl), TIMES, UNITS, 1);
    ms_os = test.test_spsc(alloc_os(fl.size()), TIMES, UNITS, 1);
    printf("[SC] freelist=%ld os=%ld %2f\n",  ms_fl, ms_os, double(ms_fl) / ms_os);

    // [1 thread]
    perf_mpmc perf_mpmc;
    auto rc_fl = perf_mpmc.test(alloc_fl(fl), 2, 1);
    auto rc_os = perf_mpmc.test(alloc_os(fl.size()), 2, 1);
    printf("[MC] freelist=%ld,%ld os=%ld,%ld %2f\n", 
        rc_fl.first, rc_fl.second, rc_os.first, rc_os.second,
        double(rc_os.first + rc_os.second) / (rc_fl.first + rc_fl.second));
}


////////////////////////////////////////////////////////////////////////////////
inline void freelist_mc(uint32_t size)
{
    typedef eco::lockfree::freelist<eco::lockfree::stack_mc> freelist_t;
    eco::lockfree::freepolicy policy;
    policy.memory_size(perf_freelist::SIZE * 2);
    eco::lockfree::cachepool  pool(policy);
    ASSERT_TRUE(pool.ready());
    freelist_t fl(pool, size, 32);
    uint32_t TIMES = 50000;
    uint32_t UNITS = 1024;

    // [main thread]
    perf_freelist::perf test(fl.size());
    int64_t ms_fl = test.test_sync(perf_freelist::alloc_fl(fl), TIMES, UNITS);
    int64_t ms_os = test.test_sync(perf_freelist::alloc_os(fl.size()), TIMES, UNITS);
    printf("[MT] freelist=%ld os=%ld %2f (%u)\n",  ms_fl, ms_os, double(ms_fl) / ms_os, size);
    
    // [1 thread]
    ms_os = test.test_mpc(perf_freelist::alloc_os(fl.size()), TIMES, UNITS, 1);
    ms_fl = test.test_mpc(perf_freelist::alloc_fl(fl), TIMES, UNITS, 1);
    printf("[T1] freelist=%ld os=%ld %2f (%u)\n",  ms_fl, ms_os, double(ms_fl) / ms_os, size);

    // [2 thread]
    ms_os = test.test_mpc(perf_freelist::alloc_os(fl.size()), TIMES, UNITS, 2);
    ms_fl = test.test_mpc(perf_freelist::alloc_fl(fl), TIMES, UNITS, 2);
    printf("[T2] freelist=%ld os=%ld %2f (%u)\n",  ms_fl, ms_os, double(ms_fl) / ms_os, size);

    // [3 thread]
    ms_os = test.test_mpc(perf_freelist::alloc_os(fl.size()), TIMES, UNITS, 3);
    ms_fl = test.test_mpc(perf_freelist::alloc_fl(fl), TIMES, UNITS, 3);
    printf("[T3] freelist=%ld os=%ld %2f (%u)\n",  ms_fl, ms_os, double(ms_fl) / ms_os, size);
}
////////////////////////////////////////////////////////////////////////////////
TEST_F(perf_freelist, mc)
{
    freelist_mc(8);
    freelist_mc(144);
    freelist_mc(512);
}


////////////////////////////////////////////////////////////////////////////////
inline void freelist_mpmc(uint32_t size)
{
    typedef eco::lockfree::freelist<eco::lockfree::stack_mc> freelist_t;
    eco::lockfree::freepolicy policy;
    policy.memory_size(perf_freelist::SIZE * 2);
    eco::lockfree::cachepool  pool(policy);
    ASSERT_TRUE(pool.ready());
    freelist_t fl(pool, size, 64);
    
    // [1 thread]
    perf_mpmc perf;
    auto rc_fl = perf.test(perf_freelist::alloc_fl(fl), 2, 1);
    auto rc_os = perf.test(perf_freelist::alloc_os(fl.size()), 2, 1);
    printf("[T1] freelist=%ld,%ld os=%ld,%ld %2f (%u)\n",  
        rc_fl.first, rc_fl.second, rc_os.first, rc_os.second,
        double(rc_os.first + rc_os.second) / (rc_fl.first + rc_fl.second), size);

    // [2 thread]
    rc_fl = perf.test(perf_freelist::alloc_fl(fl), 2, 2);
    rc_os = perf.test(perf_freelist::alloc_os(fl.size()), 2, 2);
    printf("[T2] freelist=%ld,%ld os=%ld,%ld %2f (%u)\n",  
        rc_fl.first, rc_fl.second, rc_os.first, rc_os.second,
        double(rc_os.first + rc_os.second) / (rc_fl.first + rc_fl.second), size);

    // [3 thread]
    rc_fl = perf.test(perf_freelist::alloc_fl(fl), 2, 3);
    rc_os = perf.test(perf_freelist::alloc_os(fl.size()), 2, 3);
    printf("[T3] freelist=%ld,%ld os=%ld,%ld %2f (%u)\n",  
        rc_fl.first, rc_fl.second, rc_os.first, rc_os.second,
        double(rc_os.first + rc_os.second) / (rc_fl.first + rc_fl.second), size);

    // [4 thread]
    rc_fl = perf.test(perf_freelist::alloc_fl(fl), 2, 4);
    rc_os = perf.test(perf_freelist::alloc_os(fl.size()), 2, 4);
    printf("[T4] freelist=%ld,%ld os=%ld,%ld %2f (%u)\n",  
        rc_fl.first, rc_fl.second, rc_os.first, rc_os.second,
        double(rc_os.first + rc_os.second) / (rc_fl.first + rc_fl.second), size);
}
////////////////////////////////////////////////////////////////////////////////
TEST_F(perf_freelist, mpmc_512)
{
    freelist_mpmc(8);
    freelist_mpmc(144);
    freelist_mpmc(512);
}
