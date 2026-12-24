#pragma once
#include "RHI/GraphicsDevice.h"
#include "RHI/ResourceSlots.h"
#include "RHI/SpriteStreams.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

typedef void* SDL_GLContext;

// ══════════════════════════════════════════════════════════════════════════════
//  GLDevice — OpenGL 3.3 Core (macOS'ta 4.1 Core) backend'i
//
//  Motorun ilk günden beri kullandığı yol. Batch instance düzeni ve shader'ı
//  Metal/Vulkan backend'leriyle bire bir aynı sonucu üretir.
//
//  Gönderim maliyeti:
//   • Instance verisi halka (ring) VBO'ya yazılır; GPU'nun henüz okuyor
//     olabileceği bölgeye asla yazılmaz, orphan yalnız halka başa sarınca.
//   • Doku/program/VAO/VP durumu önbelleklenir; değişmeyen bağlama atlanır.
//     Başka GL kodunun bu durumu değiştirebildiği her noktada önbellek
//     geçersiz kılınır (invalidateStateCache).
// ══════════════════════════════════════════════════════════════════════════════
class GLDevice final : public GraphicsDevice {
public:
    ~GLDevice() override;

    RenderBackend backend() const override { return RenderBackend::OpenGL; }
    const char*   deviceName() const override { return m_deviceName.c_str(); }
    const char* presentationMode() const override;
    std::uint32_t maxTextureDimension() const override { return m_maxTextureDimension; }
    std::uint32_t maxTargetDimension() const override { return m_maxTargetDimension; }

    bool init(SDL_Window* window, bool vsync) override;
    void shutdown() override;
    void onResize(int drawableWidth, int drawableHeight) override;

    bool beginFrame(bool present = true) override;
    bool waitIdle() override;
    void endFrame() override;
    bool isFrameActive() const override {return m_frameActive;}

    void bindRenderTarget(RenderTargetHandle target) override;
    void clear(float r, float g, float b, float a) override;
    void setViewport(int x, int y, int width, int height) override;
    void setScissor(int x, int y, int width, int height) override;
    void clearScissor() override;

    TextureHandle createTexture(const TextureDesc& desc) override;

    bool          replaceTexture(TextureHandle texture, const TextureDesc& desc) override;
    void          destroyTexture(TextureHandle texture) override;
    void          updateTexture(TextureHandle texture, const void* rgbaPixels) override;
    bool          getTextureSize(TextureHandle texture, int& w, int& h) const override;

    RenderTargetHandle createRenderTarget(int width, int height,
                                          RenderTargetFormat format) override;
    RenderTargetHandle currentRenderTarget() const override { return m_currentTarget; }
    bool targetSize(RenderTargetHandle target, int& width, int& height) const override;
    void               destroyRenderTarget(RenderTargetHandle target) override;
    TextureHandle      renderTargetTexture(RenderTargetHandle target) const override;
    bool               readRenderTarget(RenderTargetHandle target,
                                        std::vector<unsigned char>& outRGBA,
                                        int& outWidth, int& outHeight) override;
    RHI::ReadbackCapabilities asyncReadbackCapabilities() const override;
    RHI::ReadbackRequestResult enqueueReadback(RenderTargetHandle target,std::uint64_t maxBytes) override;
    RHI::ReadbackPollResult pollReadback(RHI::ReadbackHandle handle,RHI::ReadbackData& output) override;
    bool cancelReadback(RHI::ReadbackHandle handle) override;
    void collectReadbacks() override;
    RHI::ReadbackStats readbackStats() const override {return m_readbacks.stats();}
    void               requestBackbufferCapture() override { m_captureRequested = true; }
    float              lastGpuFrameMs() const override { return m_gpuFrameMs; }
    bool               fetchCapture(std::vector<unsigned char>& outRGBA,
                                    int& outWidth, int& outHeight) override;

    void submitBatch(const BatchDrawDesc& desc) override;
    void submitMesh(const MeshDrawDesc& desc) override;

    InstanceBufferHandle createInstanceBuffer(const QuadInstance* data, size_t count) override;
    void updateInstanceBuffer(InstanceBufferHandle buffer, const QuadInstance* data,
                              size_t count) override;
    void destroyInstanceBuffer(InstanceBufferHandle buffer) override;
    void submitRetained(const RetainedDrawDesc& desc) override;
    bool supportsSpriteStreams() const override { return true; }
    InstanceBufferHandle createSpriteBuffer(const SpriteStreamUpdate& update) override;
    void updateSpriteBuffer(InstanceBufferHandle buffer, const SpriteStreamUpdate& update) override;
    void destroySpriteBuffer(InstanceBufferHandle buffer) override;
    void submitSpriteBuffer(const RetainedDrawDesc& desc) override;
    ShaderHandle createShader(const ShaderDesc& desc, std::string& error) override;
    void         destroyShader(ShaderHandle shader) override;
    void drawFullscreen(const FullscreenDesc& desc) override;

    NativeDeviceInfo nativeInfo() const override;
    bool          beginNativePass(NativePass& out) override;
    void          nativeStateChanged() override {
        invalidateStateCache();
        for(auto& sprite:m_sprites) sprite.attributeFirst=~size_t(0);
    }
    bool          nativeTexture(TextureHandle texture, NativeTexture& out) const override;

    // ── 3D (RHI/RHI3D.h) ─────────────────────────────────────────────────────
    bool supports3D() const override { return m_glContext != nullptr; }
    MeshHandle createMesh(const MeshDesc& desc) override;
    void destroyMesh(MeshHandle mesh) override;
    RenderTargetHandle createDepthRenderTarget(int width, int height, RenderTargetFormat format) override;
    RenderTargetHandle createShadowTarget(int size) override;
    RenderTargetHandle createDepthTarget(int width, int height) override;
    RenderTargetHandle createVelocityTarget(int width, int height) override;
    RenderTargetHandle createMipRenderTarget(int width, int height, RenderTargetFormat format) override;
    bool generateTargetMips(RenderTargetHandle target) override;
    bool supportsScreenPasses3D() const override { return m_glContext != nullptr && !m_3DFailed; }
    bool drawScreenPass3D(const ScreenPass3DDesc& desc) override;
    void begin3DPass(const Frame3DUniforms& frame, const Pass3DDesc& pass) override;
    void drawMesh3D(const Mesh3DDraw& draw) override;
    void drawMesh3DInstanced(const Mesh3DDraw& draw, const Object3DUniforms* objects, std::uint32_t count) override;
    std::uint32_t uploadSkin3D(const glm::mat4* joints, std::size_t count, const glm::mat4& unweighted) override;
    std::uint32_t streamVertices3D(const Vertex3D* vertices, std::size_t count) override;
    void drawSky3D(const Sky3DUniforms& sky) override;
    void drawLines3D(const LineVertex3D* vertices, std::size_t count, bool depthTest) override;
    void end3D() override;

private:
    // Batch programları: instanced quad ve üçgen listesi (mesh) aynı fragment
    // shader'ını paylaşır. Uniform değerleri program durumudur; önbellek de
    // program başınadır.
    struct ProgramState {
        unsigned int  id = 0;
        int           vpLocation = -1;
        int           lightingLocation = -1;
        mutable bool  vpValid = false;
        glm::mat4     lastVP{1.f};
        mutable bool  lightingValid = false;
        std::uint64_t lightingKey = 0;
        // Işık bloğundan yüklenen vec4 sayısı: varsayılan program yalnız ışık
        // kısmını, kullanıcı shader'ı bloğun tamamını (TIME + parametreler) okur.
        int           lightingVec4s = 2 + 3 * static_cast<int>(RHI::kMaxLights);
    };
    // Kullanıcı shader'ı: aynı fragment iki köşe aşamasıyla (quad, mesh) bağlanır.
    struct CustomShader {
        ProgramState quad;
        ProgramState mesh;
    };
    struct RenderTarget {
        unsigned int fbo      = 0;
        unsigned int colorTex = 0;
        TextureHandle colorHandle = 0;
        unsigned int depthRbo = 0;
        unsigned int depthTex = 0;   // gölge hedefi: karşılaştırmalı derinlik dokusu
        bool         shadowOnly = false;
        bool         depthSampled = false;   // createDepthTarget: sapmasız, ekran geçişlerinde örneklenir
        bool         velocity = false;       // createVelocityTarget: colorTex RG16F hız
        int          mipLevels = 1;          // createMipRenderTarget: colorTex'in düzey sayısı
        int          width    = 0;
        int          height   = 0;
        RenderTargetFormat format=RenderTargetFormat::RGBA8;
    };

    void createBatchResources();
    void destroyBatchResources();
    // Instance attribute işaretçilerini halkadaki bölgenin başına yönlendirir
    // (macOS GL 4.1'de base-instance yok; ofset işaretçiye gömülür).
    void pointInstanceAttributes(size_t byteOffset);
    // Önbelleklenen GL durumunu "bilinmiyor" yapar; sonraki batch her şeyi
    // yeniden bağlar. const: getTextureSize gibi const yollardan da çağrılır.
    void invalidateStateCache() const;
    // Örnekleme kodu (≠ 0) için sampler nesnesi.
    unsigned int samplerFor(TextureHandle texture, SamplerCode code);
    // Doku/sampler/karışım/program/VP durumunu kurar (batch ve kalıcı çizim ortak).
    void bindDrawState(ProgramState& program, const TextureHandle* textures,
                       size_t textureCount, const SamplerCode* samplers, BlendMode blend,
                       const glm::mat4& viewProjection,
                       const LightingUniforms* lighting, std::uint64_t revision);
    void initProgram(ProgramState& program, const char* vertexSrc);
    // Çizimin programı: kullanıcı shader'ı varsa onunki (yoksa varsayılan).
    ProgramState& programFor(ShaderHandle shader, bool mesh);

    SDL_Window*   m_window    = nullptr;
    SDL_GLContext m_glContext = nullptr;
    bool m_frameActive=false;
    std::string   m_deviceName = "OpenGL";

    ProgramState m_quadProgram;
    ProgramState m_meshProgram;
    // handle = index + 1; boş yuva = nullptr.
    std::vector<std::unique_ptr<CustomShader>> m_shaders;

    // Batch kaynakları
    unsigned int m_vao      = 0;
    unsigned int m_vbo      = 0;
    unsigned int m_ibo      = 0;
    unsigned int m_fallbackTexture = 0;   // kullanılmayan sampler unit'leri için
    // Mesh kaynakları (her çizimde yeniden doldurulan akış tamponları)
    unsigned int m_meshVao  = 0;
    unsigned int m_meshVbo  = 0;
    unsigned int m_meshIbo  = 0;

    // Tam ekran (post-processing) programı; köşe tamponu yok (boş VAO).
    unsigned int m_postProgram = 0;
    unsigned int m_postVao     = 0;
    int          m_postParamsLoc = -1;
    int          m_postPassLoc   = -1;
    int          m_postFlipLoc   = -1;
    size_t       m_maxQuadsPerBatch = 0;

    // Halka instance buffer'ı: kapasite = kRingBatches × batch başına azami bayt.
    static constexpr size_t kRingBatches = 4;
    size_t       m_ringCapacity = 0;
    size_t       m_ringOffset   = 0;

    // Durum önbelleği (kUnknownGL = bilinmiyor → mutlaka bağla)
    static constexpr unsigned int kUnknownGL = 0xFFFFFFFFu;
    mutable unsigned int m_boundTex[RHI::kMaxBatchTextures] = {};
    mutable unsigned int m_boundProgram = kUnknownGL;
    mutable bool         m_vaoBound     = false;   // m_vao (instanced quad) bağlı mı
    mutable unsigned int m_boundSampler[RHI::kMaxBatchTextures] = {};
    mutable bool         m_blendValid   = false;
    BlendMode            m_blend        = BlendMode::Mix;

    // Dokunun oluşturulurkenki filtresi ve mipmap'i (örnekleme kodu çözümü için).
    struct TextureInfo {
        TextureFilter filter = TextureFilter::LinearMipmap;
        bool          mips   = false;
    };
    std::unordered_map<unsigned int, TextureInfo> m_textureInfo;
    // GL adına boyut, içerik, filtre ve mipmap'i (yeniden) yazar.
    bool specifyTexture(unsigned int id, const TextureDesc& desc);
    unsigned int textureName(TextureHandle handle) const {
        const auto name=m_textureSlots.index(handle);
        return name==RHI::ResourceSlots::invalid ? 0u : static_cast<unsigned int>(name);
    }
    // Sampler nesneleri: (filtre 3 × kenar 3 × mipmap 2); 0 = henüz yok.
    static constexpr size_t kSamplerSlots = 18;
    unsigned int m_samplers[kSamplerSlots] = {};

    // Kalıcı instance tamponları: handle = index + 1; 0 = boş yuva.
    struct RetainedBuffer {
        unsigned int vbo   = 0;
        size_t       count = 0;
    };
    std::vector<RetainedBuffer> m_retained;
    RHI::ResourceSlots m_retainedSlots,m_spriteSlots,m_targetSlots,m_shaderSlots,m_textureSlots;
    struct SpriteBuffer {
        struct Version {unsigned int name=0;size_t capacity=0;std::uint64_t revision=0,lastUse=0;};
        struct Stream {std::vector<Version> versions;size_t current=0;bool versioned=false;};
        unsigned int transforms=0, appearances=0, vao=0;
        size_t count=0, attributeFirst=~size_t(0);
        SpriteStreamHistory history;
        Stream transformVersions,appearanceVersions;
    };
    std::vector<SpriteBuffer> m_sprites;
    void collectStreamFences();
    std::deque<std::pair<void*,std::uint64_t>> m_streamFences;
    std::uint64_t m_streamCompleted=0;
    bool m_streamingDrawn=false;

    // handle = index + 1  (0 = varsayılan framebuffer)
    std::vector<RenderTarget> m_targets;
    RenderTargetHandle        m_currentTarget = kDefaultRenderTarget;
    int m_drawableWidth  = 0;
    std::uint32_t m_maxTextureDimension=0,m_maxTargetDimension=0;
    int m_drawableHeight = 0;

    // Ekran görüntüsü
    bool m_captureRequested = false;
    std::vector<unsigned char> m_captureData;
    int  m_captureWidth = 0, m_captureHeight = 0;
    struct AsyncReadback {unsigned int buffer=0;void* fence=nullptr;};
    RHI::ReadbackQueue<AsyncReadback> m_readbacks;
    void releaseReadback(AsyncReadback& job);
    RHI::ReadbackState readbackState(const AsyncReadback& job);

    // ── 3D kaynakları ────────────────────────────────────────────────────────
    struct Mesh3D {
        unsigned int vao = 0, vbo = 0, ibo = 0;
        std::uint32_t indexCount = 0;
    };
    std::vector<Mesh3D> m_meshes3D;
    RHI::ResourceSlots  m_meshSlots;
    // 0 mesh, 1 gölge (yalnız derinlik), 2 gökyüzü, 3 çizgi, 4 giydirmeli mesh, 5 giydirmeli gölge
    // 0 mesh, 1 gölge, 2 gök, 3 çizgi, 4-5 giydirmeli mesh/gölge, 6-7 kopyalı mesh/gölge
    // 0 mesh, 1 gölge, 2 gök, 3 çizgi, 4/5 giydirmeli mesh/gölge, 6/7 kopyalı
    // mesh/gölge, 8/9/10 hız (tekli, giydirmeli, kopyalı).
    unsigned int m_programs3D[11] = {};
    bool         m_3DReady = false, m_3DFailed = false;
    // Kare ve çizim blokları tek bir akış UBO'suna yazılır (halka; başa
    // sarınca orphan). Bölge hizası GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT.
    unsigned int m_uniformRing3D = 0;
    size_t       m_uniformCapacity3D = 0, m_uniformOffset3D = 0, m_uniformAlign3D = 256;
    // Geçiş boyunca bağlı kalan bloklar: kare (bağ 0) ve kümelenmiş ışıklar
    // (bağ 4, gölge geçişinde yok). Bağlı aralıklar depolamayı değil arabellek
    // nesnesini gösterir: halka sarınca (glBufferData yeni depolama verir)
    // yeniden yazılıp bağlanırlar, yoksa geçişin kalanı yazılmamış bellek okur.
    Frame3DUniforms            m_passFrame3D{};
    std::vector<unsigned char> m_passLights3D;
    bool                       m_passBlocks3D = false;
    unsigned int m_lineVao3D = 0, m_lineVbo3D = 0;
    // Bükülmüş mesh akışları: her kare baştan kullanılan VAO/VBO havuzu
    // (indeks tamponu çizimde mesh'inkinden bağlanır).
    struct VertexStream3D { unsigned int vao = 0, vbo = 0; };
    std::vector<VertexStream3D> m_vertexStreams3D;
    std::size_t m_vertexStreamsUsed3D = 0;
    unsigned int m_white3D = 0, m_flatNormal3D = 0, m_noShadow3D = 0;
    // (yakın, doğrusal) × kenar 3 × mipmap 2
    unsigned int m_samplers3D[12] = {};
    unsigned int m_shadowSampler3D = 0;
    // Panorama: u yönünde tekrar, v'de kenarda kalır; [0] mipmap'siz, [1] mipmap'li doku için.
    unsigned int m_envSamplers3D[2] = {};
    float        m_maxAnisotropy3D = 1.f;
    bool         m_in3D = false, m_shadowPass3D = false;
    bool         m_velocityPass3D = false;   // hız geçişi (m_shadowPass3D de açık: doku/ışık yok)
    unsigned int m_shadowTex3D = 0, m_boundProgram3D = 0, m_boundVao3D = 0;
    unsigned int m_localShadowTex3D = 0, m_envTex3D = 0, m_envSampler3D = 0, m_occlusionTex3D = 0;
    // Ekran uzayı 3D geçişleri (screen3d): program ve kenarda kalan doğrusal / en yakın örnekleyiciler.
    unsigned int m_screenProgram3D = 0, m_screenLinear3D = 0, m_screenNearest3D = 0;
    // Ekran uzayı yansımaları: önceki karenin rengi (mip zincirli; üç doğrusal
    // örnekleyici) ve ön geçişin derinliği (yuva 9 ve 8).
    unsigned int m_reflectionSampler3D = 0, m_reflectionTex3D = 0, m_reflectionDepthTex3D = 0;
    unsigned int m_probeTex3D = 0;
    // Bu karenin giydirme blokları (çizimde halkaya yazılır: halka başa sararsa
    // önceden yazılan blok kaybolmasın).
    std::vector<Skin3DUniforms> m_skins3D;
    std::size_t m_skinsUsed3D = 0;
    void bindPassTextures3D();
    RenderTargetHandle createDepthOnlyTarget(int width, int height, bool sampled, bool velocity = false);
    bool ensure3D();
    void destroy3D();
    // Bloğu halkaya yazar ve bağlama noktasına bağlar.
    // range: bağlanan aralık (0 → bytes); bloğun bildirilen boyu yazılandan
    // uzunsa (kopya dizisi) halkada o kadar yer ayrılır.
    bool bindUniform3D(unsigned int binding, const void* data, size_t bytes, size_t range = 0);
    // Halkada need bayt yer yoksa başa sarar (orphan) ve geçişin bağlı
    // bloklarını yeni depolamaya yeniden yazar. Bir çizimin bütün blokları
    // önceden ayrılır: çizimin ortasında sarılıp önceki bloğu yitirmesin.
    void reserveUniform3D(size_t need);
    void writeUniform3D(unsigned int binding, const void* data, size_t bytes, size_t range);
    size_t uniformSpan3D(size_t bytes) const {
        return (bytes + m_uniformAlign3D - 1) / m_uniformAlign3D * m_uniformAlign3D;
    }
    void submitMesh3D(const Mesh3DDraw& draw, const Object3DUniforms* objects, std::uint32_t instances);
    unsigned int sampler3D(SamplerCode code, unsigned int texture);
    void useProgram3D(unsigned int program);
    const RenderTarget* targetAt(RenderTargetHandle target) const;

    // GPU kare süresi (C2.9): GL_TIME_ELAPSED sorgu halkası; sonuç hazır
    // olunca okunur, hiç beklenmez (değer birkaç kare geriden gelir).
    void collectTimers();
    static constexpr int kTimerQueries = 4;
    unsigned int m_timerQueries[kTimerQueries] = {};
    bool  m_timerPending[kTimerQueries] = {};
    std::uint64_t m_timerSerial[kTimerQueries] = {};
    int   m_timerIndex = 0;
    bool  m_timerActive = false;
    bool  m_timersSupported = false;
    float m_gpuFrameMs = -1.f;
};
