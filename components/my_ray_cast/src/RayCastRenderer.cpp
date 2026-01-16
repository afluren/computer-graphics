// 鍏夌嚎鎶曞皠娓叉煋鍣ㄥ疄鐜?
// 瀹炵幇浜嗗熀鏈殑鍏夌嚎鎶曞皠娓叉煋绠楁硶锛屽寘鎷槾褰辫绠?
#include "RayCastRenderer.hpp"
#include "VertexTransformer.hpp"
#include "intersections/intersections.hpp"

namespace MyRayCast
{
    // 閲婃斁娓叉煋缁撴灉
    // r: 娓叉煋缁撴灉
    void RayCastRenderer::release(const RenderResult &r)
    {
        auto [p, w, h] = r;
        delete[] p;
    }

    // 浼介┈鏍℃
    // rgb: 杈撳叆鐨凴GB棰滆壊
    // 杩斿洖鏍℃鍚庣殑棰滆壊
    RGB RayCastRenderer::gamma(const RGB &rgb)
    {
        return glm::sqrt(rgb);
    }

    // 娓叉煋鍦烘櫙
    // 杩斿洖娓叉煋缁撴灉
    auto RayCastRenderer::render() -> RenderResult
    {
        auto width = scene.renderOption.width;
        auto height = scene.renderOption.height;
        // 鍒涘缓鍍忕礌缂撳啿鍖?
        auto pixels = new RGBA[width * height];

        // 鎵ц椤剁偣鍙樻崲
        VertexTransformer vertexTransformer{};
        vertexTransformer.exec(spScene);

        // 鍒涘缓鐫€鑹插櫒绋嬪簭
        ShaderCreator shaderCreator{};
        for (auto &mtl : scene.materials)
        {
            shaderPrograms.push_back(shaderCreator.create(mtl, scene.textures));
        }

        // 瀵规瘡涓儚绱犺繘琛屽厜绾胯拷韪?
        for (int i = 0; i < height; i++)
        {
            for (int j = 0; j < width; j++)
            {
                // 鐢熸垚鍏夌嚎
                auto ray = camera.shoot(float(j) / float(width), float(i) / float(height));
                // 杩借釜鍏夌嚎鑾峰彇棰滆壊
                auto color = trace(ray);
                // 棰滆壊鍚庡鐞?
                color = clamp(color);
                color = gamma(color);
                pixels[(height - i - 1) * width + j] = {color, 1};
            }
        }

        return {pixels, width, height};
    }

    // 鍏夌嚎杩借釜
    // r: 杈撳叆鍏夌嚎
    // 杩斿洖璇ュ厜绾垮搴旂殑棰滆壊
    RGB RayCastRenderer::trace(const Ray& r)
{
    if (scene.pointLightBuffer.empty())
        return scene.ambient.constant;

    const auto& light = scene.pointLightBuffer[0];
    auto closestHitObj = closestHit(r);
    if (!closestHitObj)
        return scene.ambient.constant;

    auto& hitRec = *closestHitObj;
    auto shader = shaderPrograms[hitRec.material.index()];
    Vec3 ambient = shader->baseColor() * scene.ambient.constant;

    Vec3 toLight = glm::normalize(light.position - hitRec.hitPoint);
    if (glm::dot(toLight, hitRec.normal) <= 0.0f)
        return ambient;

    float lightDistance = glm::length(light.position - hitRec.hitPoint);
    Ray shadowRay{hitRec.hitPoint, toLight};
    auto shadowHit = closestHit(shadowRay);
    bool lit = (!shadowHit) || (shadowHit && shadowHit->t > lightDistance);
    if (!lit)
        return ambient;

    Vec3 direct = shader->shade(-r.direction, toLight, hitRec.normal);

    if (hitRec.triangle != nullptr)
    {
        const Triangle& tri = *hitRec.triangle;
        Vec3 vertices[3] = { tri.v1, tri.v2, tri.v3 };
        Vec3 normal = glm::normalize(tri.normal);
        Vec3 vertexColors[3];
        Vec3 cameraPos = camera.getPosition();

        for (int i = 0; i < 3; ++i)
        {
            Vec3 viewDir = glm::normalize(cameraPos - vertices[i]);
            Vec3 lightDir = glm::normalize(light.position - vertices[i]);
            if (glm::dot(lightDir, normal) <= 0.0f)
                vertexColors[i] = Vec3(0.0f);
            else
                vertexColors[i] = shader->shade(viewDir, lightDir, normal);
        }

        Vec3 bary = hitRec.barycentric;
        direct = vertexColors[0] * bary.x + vertexColors[1] * bary.y + vertexColors[2] * bary.z;
    }

    return ambient + direct * light.intensity;
}HitRecord RayCastRenderer::closestHit(const Ray &r)
    {
        HitRecord closestHit = nullopt;
        float closest = FLOAT_INF;
        // 妫€鏌ヤ笌鐞冧綋鐨勭浉浜?
        for (auto &s : scene.sphereBuffer)
        {
            auto hitRecord = Intersection::xSphere(r, s, 0.01, closest);
            if (hitRecord && hitRecord->t < closest)
            {
                closest = hitRecord->t;
                closestHit = hitRecord;
            }
        }
        // 妫€鏌ヤ笌涓夎褰㈢殑鐩镐氦
        for (auto &t : scene.triangleBuffer)
        {
            //t.material.setValue(3);
            auto hitRecord = Intersection::xTriangle(r, t, 0.01, closest);
            if (hitRecord && hitRecord->t < closest)
            {
                closest = hitRecord->t;
                closestHit = hitRecord;
            }
        }
        // 妫€鏌ヤ笌骞抽潰鐨勭浉浜?
        for (auto &p : scene.planeBuffer)
        {
            auto hitRecord = Intersection::xPlane(r, p, 0.01, closest);
            if (hitRecord && hitRecord->t < closest)
            {
                closest = hitRecord->t;
                closestHit = hitRecord;
            }
        }
        return closestHit;
    }
}






