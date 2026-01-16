#include "server/Server.hpp"

#include "MyPathTracing.hpp"

#include "VertexTransformer.hpp"
#include "intersections/intersections.hpp"

#include "glm/gtc/matrix_transform.hpp"
#include <chrono>
#include <atomic>
using namespace std::chrono;
namespace
{
    constexpr float RAY_EPS = 0.000001f;
}

namespace MyPathTracing
{

    // 线程局部的计时器 (单位：纳秒)
    // thread_local long long time_intersect = 0; // 撞击检测耗时
    // thread_local long long time_sample = 0;    // 随机数生成耗时 (抢锁嫌疑人)
    // thread_local long long time_nee = 0;       // NEE 整体逻辑耗时
    // thread_local long long count_trace = 0;    // trace 调用次数
    /**
     * Gamma校正函数
     * 对颜色进行平方根校正，模拟人眼对亮度的感知
     * @param rgb 原始颜色
     * @return 校正后的颜色
     */
    RGB MyPathTracingRenderer::gamma(const RGB &rgb)
    {
        return glm::sqrt(rgb);
    }

    /**
     * 渲染任务函数（多线程）
     * 处理指定范围内的像素行，进行路径追踪计算
     * @param pixels 像素缓冲区
     * @param width 图像宽度
     * @param height 图像高度
     * @param off 起始行偏移
     * @param step 行步长（用于多线程分配）
     */
    void MyPathTracingRenderer::renderTask(RGBA *pixels, int width, int height, int off, int step)
    {
        for (int i = off; i < height; i += step)
        { // 按步长处理行
            for (int j = 0; j < width; j++)
            {                        // 处理每行的像素
                Vec3 color{0, 0, 0}; // 初始化像素颜色

                // 多重采样抗锯齿
                for (int k = 0; k < samples; k++)
                {
                    // 在像素内随机采样
                    auto r = defaultSamplerInstance<UniformInSquare>().sample2d();
                    float rx = r.x;
                    float ry = r.y;
                    float x = (float(j) + rx) / float(width);  // 归一化x坐标
                    float y = (float(i) + ry) / float(height); // 归一化y坐标

                    // 从相机发射光线
                    auto ray = camera.shoot(x, y);
                    color += trace(ray, 0); // 路径追踪
                }
                color /= samples;                                  // 平均采样结果
                color = gamma(color);                              // Gamma校正
                pixels[(height - i - 1) * width + j] = {color, 1}; // 存储像素（翻转y坐标）
            }
        }
        // 在函数最后添加：
        // 将纳秒转换为毫秒方便阅读
        // double ms_intersect = time_intersect / 1000000.0;
        // double ms_sample = time_sample / 1000000.0;
        // double ms_nee = time_nee / 1000000.0;

        // // 为了防止多线程打印乱码，简单拼接一下字符串
        // string logMsg = "Thread [" + to_string(off) + "] Report:\n";
        // logMsg += "  Calls: " + to_string(count_trace) + "\n";
        // logMsg += "  albedo Time: " + to_string(ms_intersect) + " ms\n";
        // logMsg += "  Sampler Time:   " + to_string(ms_sample) + " ms (Inside NEE)\n";
        // logMsg += "  Total NEE Time: " + to_string(ms_nee) + " ms\n";

        // // 输出日志 (使用 getServer().logger 或者 std::cout)
        // // 建议用 cout 因为 logger 可能会被过滤
        // std::cout << logMsg << std::endl;
    }

    /**
     * 主渲染函数
     * 初始化着色器，执行多线程渲染，返回渲染结果
     * @return 渲染结果（像素数据、宽度、高度）
     */
    auto MyPathTracingRenderer::render() -> RenderResult
    {
        // 初始化着色器程序
        shaderPrograms.clear();
        ShaderCreator shaderCreator{};
        for (auto &m : scene.materials)
        {
            shaderPrograms.push_back(shaderCreator.create(m, scene.textures));
        }

        // 分配像素缓冲区
        RGBA *pixels = new RGBA[width * height]{};

        // 将局部坐标转换成世界坐标
        VertexTransformer vertexTransformer{};
        vertexTransformer.exec(spScene);

        buildAcceleration();

        // 多线程渲染
        const auto taskNums = 16; // 使用16个线程
        thread t[taskNums];
        for (int i = 0; i < taskNums; i++)
        {
            t[i] = thread(&MyPathTracingRenderer::renderTask,
                          this, pixels, width, height, i, taskNums);
        }
        for (int i = 0; i < taskNums; i++)
        {
            t[i].join(); // 等待所有线程完成
        }
        getServer().logger.log("Done...");
        return {pixels, width, height};
    }

    void MyPathTracingRenderer::buildAcceleration()
    {
        if (!useKDTree || scene.triangleBuffer.empty())
        {
            kdTree.reset();
            return;
        }
        kdTree = std::make_unique<KDTree>(scene.triangleBuffer);
    }
    /**
     * 释放渲染结果内存
     * @param r 渲染结果
     */
    void MyPathTracingRenderer::release(const RenderResult &r)
    {
        auto [p, w, h] = r;
        delete[] p; // 释放像素缓冲区
    }

    /**
     * 查找光线与最近物体的相交
     * 若启用KD树则优先使用加速结构，否则回退为线性遍历
     */
    HitRecord MyPathTracingRenderer::closestHitObject(const Ray &r)
    {
        if (!(useKDTree && kdTree && !kdTree->empty()))
        {
            return closestHitLinear(r);
        }

        float closest = FLOAT_INF;
        HitRecord best = kdTree->intersect(r, RAY_EPS, closest);
        if (best)
        {
            closest = best->t;
        }

        auto tryUpdate = [&](const HitRecord &hit)
        {
            if (hit && hit->t < closest)
            {
                closest = hit->t;
                best = hit;
            }
        };

        for (auto &s : scene.sphereBuffer)
        {
            auto hitRecord = Intersection::xSphere(r, s, RAY_EPS, closest);
            tryUpdate(hitRecord);
        }
        for (auto &p : scene.planeBuffer)
        {
            auto hitRecord = Intersection::xPlane(r, p, RAY_EPS, closest);
            tryUpdate(hitRecord);
        }
        return best;
    }

    /**
     * 线性遍历所有几何体
     * 作为KD树禁用时的基准实现
     */
    HitRecord MyPathTracingRenderer::closestHitLinear(const Ray &r)
    {
        HitRecord closestHit = nullopt;
        float closest = FLOAT_INF;

        for (auto &s : scene.sphereBuffer)
        {
            auto hitRecord = Intersection::xSphere(r, s, RAY_EPS, closest);
            if (hitRecord && hitRecord->t < closest)
            {
                closest = hitRecord->t;
                closestHit = hitRecord;
            }
        }
        for (auto &t : scene.triangleBuffer)
        {
            auto hitRecord = Intersection::xTriangle(r, t, RAY_EPS, closest);
            if (hitRecord && hitRecord->t < closest)
            {
                closest = hitRecord->t;
                closestHit = hitRecord;
            }
        }
        for (auto &p : scene.planeBuffer)
        {
            auto hitRecord = Intersection::xPlane(r, p, RAY_EPS, closest);
            if (hitRecord && hitRecord->t < closest)
            {
                closest = hitRecord->t;
                closestHit = hitRecord;
            }
        }
        return closestHit;
    }

    /**
     * 查找光线与最近光源的相交
     * 遍历所有区域光源并返回最近距离和辐射度
     */
    tuple<float, Vec3> MyPathTracingRenderer::closestHitLight(const Ray &r)
    {
        Vec3 v = {};
        HitRecord closest = getHitRecord(FLOAT_INF, {}, {}, {});

        for (auto &a : scene.areaLightBuffer)
        {
            auto hitRecord = Intersection::xAreaLight(r, a, RAY_EPS, closest->t);
            if (hitRecord && closest->t > hitRecord->t)
            {
                closest = hitRecord;
                v = a.radiance;
            }
        }

        return {closest->t, v};
    }

    /**
     * 路径追踪主函数
     * 实现蒙特卡洛路径追踪算法，递归计算光线颜色
     * @param r 光线
     * @param currDepth 当前递归深度
     * @return 光线颜色
     */
    RGB MyPathTracingRenderer::trace(const Ray &r, int currDepth)
    {
        // debug
        // getServer().logger.log("Light Count: " + std::to_string(scene.areaLightBuffer.size()));
        // count_trace++;
        // === 埋点 1: 测量相交检测时间 ===
        // auto t1 = high_resolution_clock::now();
        // 达到最大递归深度，返回环境光
        if (currDepth == depth)
            return scene.ambient.constant;

        // 查找最近的物体和光源相交
        auto hitObject = closestHitObject(r);
        auto [t, emitted] = closestHitLight(r);

        // debug
        // auto t2 = high_resolution_clock::now();
        // time_intersect += duration_cast<nanoseconds>(t2 - t1).count();

        // 如果光线击中物体
        if (hitObject && hitObject->t < t)
        {
            // auto mtlHandle = hitObject->material;
            // auto material = scene.materials[mtlHandle.index()];

            // 使用材质着色器计算散射
            // auto scattered = shaderPrograms[mtlHandle.index()]->shade(r, hitObject->hitPoint, hitObject->normal);
            // auto scatteredRay = scattered.ray;
            // auto attenuation = scattered.attenuation;
            // auto emitted = scattered.emitted;

            // // 递归追踪散射光线
            // auto next = trace(scatteredRay, currDepth + 1);
            // float n_dot_in = glm::dot(hitObject->normal, scatteredRay.direction);
            // float pdf = scattered.pdf;

            // /**
            //  * 路径追踪渲染方程实现
            //  * emitted      - Le(p, w_o) 自发光
            //  * next         - Li(p, w_i) 入射光
            //  * n_dot_in     - cos<n, w_i> 余弦项
            //  * attenuation  - BRDF 双向反射分布函数
            //  * pdf          - p(w) 概率密度函数
            //  **/
            // return emitted + attenuation * next * n_dot_in / pdf;
            // auto t3 = high_resolution_clock::now();

            auto mtlHandle = hitObject->material;
            auto shader = shaderPrograms[mtlHandle.index()];

            // 准备数据
            Vec3 hitPoint = hitObject->hitPoint;
            Vec3 N = hitObject->normal;
            Vec3 V = -r.direction; // 视线方向

            RGB L_direct = {0, 0, 0};   // 直接光照贡献
            RGB L_indirect = {0, 0, 0}; // 间接光照贡献
            // auto t10 = high_resolution_clock::now();
            // time_intersect += duration_cast<nanoseconds>(t10 - t3).count();
            // auto t11 = high_resolution_clock::now();

            // 直接光照采样
            // 因为康奈尔盒光源数量较少，所以选择全部采样

            for (const auto &light : scene.areaLightBuffer)
            {
                // 1.1 光源采样 (Uniform sampling on parallelogram)
                auto rand = defaultSamplerInstance<UniformInSquare>().sample2d();

                // P = pos + u*r1 + v*r2
                Vec3 lightPosSample = light.position + light.u * rand.x + light.v * rand.y;

                // 1.2 准备阴影光线向量
                Vec3 L_vec = lightPosSample - hitPoint;
                float distSq = glm::dot(L_vec, L_vec);
                float dist = std::sqrt(distSq);
                Vec3 L_dir = L_vec / dist; // 归一化指向光源的方向

                // 1.3 几何计算
                float cosTheta = glm::dot(N, L_dir);

                // 计算光源法线：AreaLight 由 u 和 v 定义，法线是 cross(u, v) 的方向
                Vec3 lightNormal = glm::normalize(glm::cross(light.u, light.v));
                // 注意：光源通常向下发光，或者双面发光。我们要看光线是否是从正面击中光源
                float cosLight = glm::dot(lightNormal, -L_dir);

                // 如果光在物体背面，或者光照到了光源的背面，则无贡献
                if (cosTheta > 0 && cosLight > 0)
                {

                    // 1.4 可见性测试 (Shadow Ray)
                    // 起点偏移防止自遮挡
                    Ray shadowRay(hitPoint + N * RAY_EPS, L_dir);
                    auto blocker = closestHitObject(shadowRay);
                    bool isBlocked = (blocker && blocker->t < dist - RAY_EPS);
                    // 2. 如果被挡住了，检查一下是被谁挡住了？
                    if (isBlocked)
                    {
                        // 通过 blocker 的材质索引，去场景里拿材质数据
                        auto &blockerMat = scene.materials[blocker->material.index()];

                        // 3. 关键判决：如果是玻璃 (有 ior 属性)，就赦免它！
                        if (blockerMat.hasProperty("ior"))
                        {
                            isBlocked = false; // 强制设为“未遮挡”
                        }
                    }

                    // 如果没有遮挡，或者遮挡物比光源远
                    if (!isBlocked)
                    {

                        // 1.5 计算 PDF 和 面积
                        // 平行四边形面积 = |u x v|
                        float area = glm::length(glm::cross(light.u, light.v));
                        float pdf = 1.0f / area;

                        // 1.6 渲染方程项
                        // L_dir = Le * BRDF * cos(theta) * cos(theta_light) / dist^2 / PDF
                        // BRDF (Lambertian) = albedo / PI
                        Vec3 brdf = shader->eval(L_dir, -r.direction, N);
                        Vec3 Le = light.radiance;

                        // 组装 (除以 PDF 等于 乘以 Area)
                        L_direct += Le * brdf * cosTheta * cosLight * area / distSq;
                    }
                }
            }
            // auto t4 = high_resolution_clock::now();
            // time_nee += duration_cast<nanoseconds>(t4 - t11).count();
            // 调用 Shader 获取随机反弹方向 (现在的 Lambertian 逻辑)
            auto scattered = shader->shade(r, hitPoint, N);

            // 递归追踪
            // 注意：如果下一跳击中光源，上面的 Case B 会返回 0，从而避免重复计算
            RGB Li = trace(scattered.ray, currDepth + 1);
            float n_dot_in = glm::abs(glm::dot(N, scattered.ray.direction));

            // 同样选择蒙特卡洛路径追踪
            // 渲染方程：Lo = Li * BRDF * cosTheta / PDF_scatter
            // scattered.attenuation 包含了 BRDF (albedo/PI)
            // scattered.pdf 是半球采样的 PDF
            // if (scattered.pdf > 0)
            // {
            if (scattered.isSpecular)
            {
                L_indirect = Li * scattered.attenuation;
            }
            else
            {
                L_indirect = Li * scattered.attenuation * n_dot_in / scattered.pdf;
            }
            // }

            // 最终结果 = 直接光 + 间接光 + 自发光(如果物体本身发光)
            // 注意：hitObject本身不包含自发光信息，除非通过材质或AreaLightBuffer关联，
            // 这里暂时假设普通物体不发光，发光都在 Case B 处理了。
            return L_direct + L_indirect;
        }
        // 如果光线击中光源
        else if (t != FLOAT_INF)
        {
            // 因为加入了直接光源的部分，所以在真的击中光源时，
            // 除了第一次，之后就不用再考虑光源的部分了
            if (currDepth == 0)
            {
                return emitted;
            }
            else
            {
                return Vec3{0};
            }
        }
        // 光线未击中任何物体
        else
        {
            return Vec3{0};
        }
    }
}
