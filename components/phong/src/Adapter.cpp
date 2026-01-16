#include "component/RenderComponent.hpp"
#include "server/Server.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/epsilon.hpp>
#include <algorithm>

namespace Phong
{
    using namespace std;
    using namespace NRenderer;

    // 继承RenderComponent, 复写render接口
    class Adapter : public RenderComponent
    {
        void render(SharedScene spScene)
        {
            getServer().logger.log("Simply Output some color");

            int height = spScene->renderOption.height;
            int width = spScene->renderOption.width;
            RGBA* pixels = new RGBA[height * width]{};
            for (int i = 0; i < height; i++)
            {
                for (int j = 0; j < width; j++)
                {
                    pixels[i * width + j] = { float(i) / float(height), float(j) / float(width), 1.f, 1.f };
                }
            }
            Vec3 lightPos = { 2.0f, 2.0f, 2.0f }; //点光源
            Vec3 cameraPos = { 0.0f, 0.0f, 3.0f }; //摄像机位置

            // 材质参数（可随便玩）
            Vec3 ka = { 0.08f, 0.08f, 0.08f };    // 环境
            Vec3 kd = { 0.9f, 0.6f, 0.5f };      // 漫反射
            Vec3 ks = { 1.0f, 1.0f, 1.0f };      // 镜面反射
            float shininess = 32.0f;             // 高光指数
            float cx = 0.5f * width;
            float cy = 0.5f * height;
            float aspect = float(height) / float(width);// 保证形状比例


            for (int i = 0; i < height; i++) {
                for (int j = 0; j < width; j++) {
                    // 屏幕坐标映射到单位圆

                    float nx = ((j - cx) / cx);
                    float ny = -((i - cy) / cy) * aspect;
                    float r2 = nx * nx + ny * ny;
                    Vec3 color = { 0.1f, 0.1f, 0.1f }; // 背景颜色初始化
                    if (r2 <= 1.0f) {
                        float nz = glm::sqrt(max(0.f, 1.f - r2));
                        Vec3 N = glm::normalize(Vec3(nx, ny, nz)); // 法向量
                        Vec3 P = N; // 点
                        Vec3 L = glm::normalize(lightPos - P); // 光线
                        Vec3 V = glm::normalize(cameraPos - P); // 视线
                        Vec3 R = glm::reflect(-L, N); // 反射光线

                        float ndotl = max(0.f, glm::dot(N, L));
                        float rdotv = max(0.f, glm::dot(R, V));

                        Vec3 ambient = ka;
                        Vec3 diffuse = kd * ndotl;
                        Vec3 specular = ks * glm::pow(rdotv, shininess);

                        color = ambient + diffuse + specular;
                        color = glm::clamp(color, 0.f, 1.f);
                        pixels[i * width + j] = { color.x, color.y, color.z, 1.f };
                    }
                }
            }


            // 输出颜色
            getServer().screen.set(pixels, width, height);
            delete[] pixels;

            // logger
            getServer().logger.log("common...");
            getServer().logger.success("success...");
            getServer().logger.warning("warning...");
            getServer().logger.error("error...");
        }
    };
};
// REGISTER_RENDERER(Name, Description, Class)
REGISTER_RENDERER(Phong, "Simply output some color. (This is description)", Phong::Adapter);