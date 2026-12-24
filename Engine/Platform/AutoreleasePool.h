#pragma once

// ══════════════════════════════════════════════════════════════════════════════
//  AutoreleasePool — macOS'un geçici nesnelerini kapsam sonunda bırakır
//
//  Metal ve Cocoa çağrıları "autoreleased" nesne döndürür (komut tamponu,
//  kodlayıcı, olay...). C++ ile yazılmış bir ana döngüde onları boşaltan kimse
//  yoktur: havuzsuz kalan her nesne uygulama kapanana kadar yaşar ve bellek her
//  karede büyür. Ana döngü her kareyi bu kapsamın içinde çalıştırır. Öteki
//  platformlarda hiçbir şey yapmaz.
// ══════════════════════════════════════════════════════════════════════════════
#if defined(__APPLE__)
extern "C" void* objc_autoreleasePoolPush(void);
extern "C" void  objc_autoreleasePoolPop(void* pool);
#endif

class AutoreleasePool {
public:
#if defined(__APPLE__)
    AutoreleasePool() : m_pool(objc_autoreleasePoolPush()) {}
    ~AutoreleasePool() { objc_autoreleasePoolPop(m_pool); }
#else
    AutoreleasePool() {}
    ~AutoreleasePool() {}
#endif
    AutoreleasePool(const AutoreleasePool&) = delete;
    AutoreleasePool& operator=(const AutoreleasePool&) = delete;

private:
#if defined(__APPLE__)
    void* m_pool;
#endif
};
