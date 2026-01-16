#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#define TINYOBJLOADER_IMPLEMENTATION
#include "tiny_obj_loader.hpp"

namespace fs = std::filesystem;

namespace
{
    struct Vec3f
    {
        float x{0.f};
        float y{0.f};
        float z{0.f};
    };

    struct Preset
    {
        Vec3f diffuse;
        Vec3f specular;
        float shininess;
        Vec3f albedo;
        float roughness;
        float ior;
        Vec3f absorption;
    };

    struct MaterialData
    {
        std::string name;
        Vec3f diffuse{0.7f, 0.7f, 0.7f};
        Vec3f specular{0.04f, 0.04f, 0.04f};
        float shininess = 16.f;
        Vec3f albedo{0.7f, 0.7f, 0.7f};
        float roughness = 0.5f;
        float ior = 1.5f;
        Vec3f absorption{0.f, 0.f, 0.f};
    };

    using PresetTable = std::unordered_map<std::string, Preset>;

    constexpr float kEpsilon = 1e-6f;

    PresetTable buildPresetTable()
    {
        return {
            { "tin", Preset{
                {0.65f, 0.62f, 0.60f},
                {0.92f, 0.92f, 0.92f},
                32.f,
                {0.62f, 0.60f, 0.58f},
                0.35f,
                2.3f,
                {3.9f, 3.0f, 2.5f}
            }},
            { "copper", Preset{
                {0.95f, 0.64f, 0.54f},
                {0.98f, 0.86f, 0.76f},
                64.f,
                {0.94f, 0.63f, 0.55f},
                0.25f,
                2.2f,
                {3.12f, 2.34f, 2.09f}
            }},
            { "carbon", Preset{
                {0.16f, 0.16f, 0.16f},
                {0.04f, 0.04f, 0.04f},
                8.f,
                {0.15f, 0.15f, 0.15f},
                0.6f,
                2.7f,
                {0.0f, 0.0f, 0.0f}
            }},
            { "iron", Preset{
                {0.56f, 0.57f, 0.58f},
                {0.82f, 0.82f, 0.82f},
                48.f,
                {0.55f, 0.56f, 0.58f},
                0.55f,
                2.5f,
                {3.1f, 2.7f, 2.3f}
            }},
            { "default", Preset{
                {0.73f, 0.73f, 0.73f},
                {0.2f, 0.2f, 0.2f},
                16.f,
                {0.73f, 0.73f, 0.73f},
                0.4f,
                1.5f,
                {0.0f, 0.0f, 0.0f}
            }}
        };
    }

    Vec3f operator+(const Vec3f& lhs, const Vec3f& rhs)
    {
        return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
    }

    Vec3f operator-(const Vec3f& lhs, const Vec3f& rhs)
    {
        return { lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z };
    }

    Vec3f operator*(const Vec3f& lhs, float scalar)
    {
        return { lhs.x * scalar, lhs.y * scalar, lhs.z * scalar };
    }

    Vec3f cross(const Vec3f& a, const Vec3f& b)
    {
        return {
            a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x
        };
    }

    float dot(const Vec3f& a, const Vec3f& b)
    {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    float length(const Vec3f& v)
    {
        return std::sqrt(dot(v, v));
    }

    Vec3f normalize(const Vec3f& v)
    {
        const float len = length(v);
        if (len < kEpsilon)
        {
            return {0.f, 0.f, 0.f};
        }
        const float inv = 1.0f / len;
        return { v.x * inv, v.y * inv, v.z * inv };
    }

    std::string sanitizeName(std::string name)
    {
        if (name.empty())
        {
            return "Unnamed";
        }
        for (char& c : name)
        {
            if (std::isspace(static_cast<unsigned char>(c)))
            {
                c = '_';
            }
        }
        return name;
    }

    std::optional<Preset> getPreset(const PresetTable& table, const std::string& key)
    {
        if (key.empty())
        {
            return std::nullopt;
        }
        auto lower = key;
        for (char& c : lower)
        {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        auto it = table.find(lower);
        if (it != table.end())
        {
            return it->second;
        }
        return std::nullopt;
    }

    void applyPreset(MaterialData& material, const Preset& preset)
    {
        material.diffuse = preset.diffuse;
        material.specular = preset.specular;
        material.shininess = preset.shininess;
        material.albedo = preset.albedo;
        material.roughness = preset.roughness;
        material.ior = preset.ior;
        material.absorption = preset.absorption;
    }

    Vec3f readVec3(const std::vector<float>& src, int index)
    {
        const size_t base = static_cast<size_t>(index) * 3u;
        if (base + 2 >= src.size())
        {
            return {};
        }
        return { src[base], src[base + 1], src[base + 2] };
    }

    struct Triangle
    {
        Vec3f v0;
        Vec3f v1;
        Vec3f v2;
        Vec3f n0;
        Vec3f n1;
        Vec3f n2;
        Vec3f faceNormal;
        std::string material;
        std::string name;
    };

    struct ShapeOutput
    {
        std::string modelName;
        std::vector<Triangle> triangles;
    };

    MaterialData makeMaterialData(const tinyobj::material_t& src, const std::string& name, const std::optional<Preset>& presetOpt)
    {
        MaterialData data;
        data.name = name;

        if (presetOpt)
        {
            applyPreset(data, *presetOpt);
        }
        else
        {
            data.diffuse = { src.diffuse[0], src.diffuse[1], src.diffuse[2] };
            data.specular = { src.specular[0], src.specular[1], src.specular[2] };
            data.shininess = src.shininess > kEpsilon ? src.shininess : 16.f;
            data.albedo = data.diffuse;
        }
        return data;
    }

    MaterialData makeDefaultMaterial(const std::string& name, const PresetTable& presets, const std::optional<Preset>& presetOpt)
    {
        MaterialData data;
        data.name = name;
        if (presetOpt)
        {
            applyPreset(data, *presetOpt);
        }
        else
        {
            applyPreset(data, presets.at("default"));
        }
        return data;
    }

    void writeMaterial(std::ostream& os, const MaterialData& mat)
    {
        os << "Material " << mat.name << " 1\n";
        os << "Prop diffuseColor RGB "
           << mat.diffuse.x << ' '
           << mat.diffuse.y << ' '
           << mat.diffuse.z << '\n';
        os << "Prop specularColor RGB "
           << mat.specular.x << ' '
           << mat.specular.y << ' '
           << mat.specular.z << '\n';
        os << "Prop specularEx Float " << mat.shininess << '\n';
        os << "Prop albedo RGB "
           << mat.albedo.x << ' '
           << mat.albedo.y << ' '
           << mat.albedo.z << '\n';
        os << "Prop roughness Float " << mat.roughness << '\n';
        os << "Prop ior Float " << mat.ior << '\n';
        os << "Prop absorption Vec3 "
           << mat.absorption.x << ' '
           << mat.absorption.y << ' '
           << mat.absorption.z << '\n';
        os << '\n';
    }

    void writeTriangle(std::ostream& os, const Triangle& tri, std::size_t index)
    {
        os << "Triangle " << tri.name << '_' << index << ' ' << tri.material << '\n';
        os << "N "
           << tri.faceNormal.x << ' '
           << tri.faceNormal.y << ' '
           << tri.faceNormal.z << '\n';
        os << "V1 "
           << tri.v0.x << ' '
           << tri.v0.y << ' '
           << tri.v0.z << '\n';
        os << "V2 "
           << tri.v1.x << ' '
           << tri.v1.y << ' '
           << tri.v1.z << '\n';
        os << "V3 "
           << tri.v2.x << ' '
           << tri.v2.y << ' '
           << tri.v2.z << '\n';
        os << '\n';
    }

    Triangle buildTriangle(const tinyobj::attrib_t& attrib,
                           const tinyobj::index_t& i0,
                           const tinyobj::index_t& i1,
                           const tinyobj::index_t& i2,
                           const std::string& materialName,
                           const std::string& baseName)
    {
        Triangle tri{};
        tri.material = materialName;
        tri.name = baseName;
        tri.v0 = readVec3(attrib.vertices, i0.vertex_index);
        tri.v1 = readVec3(attrib.vertices, i1.vertex_index);
        tri.v2 = readVec3(attrib.vertices, i2.vertex_index);

        if (i0.normal_index >= 0 && i1.normal_index >= 0 && i2.normal_index >= 0)
        {
            tri.n0 = readVec3(attrib.normals, i0.normal_index);
            tri.n1 = readVec3(attrib.normals, i1.normal_index);
            tri.n2 = readVec3(attrib.normals, i2.normal_index);
            tri.faceNormal = normalize((tri.n0 + tri.n1 + tri.n2) * (1.f / 3.f));
        }
        else
        {
            Vec3f edge1 = tri.v1 - tri.v0;
            Vec3f edge2 = tri.v2 - tri.v0;
            tri.faceNormal = normalize(cross(edge1, edge2));
            tri.n0 = tri.n1 = tri.n2 = tri.faceNormal;
        }
        return tri;
    }

    std::string buildModelName(const tinyobj::shape_t& shape, std::size_t index)
    {
        std::string base = sanitizeName(shape.name);
        if (base.empty())
        {
            base = "Shape";
        }
        return base + "_" + std::to_string(index);
    }

    std::vector<ShapeOutput> convertShapes(const tinyobj::attrib_t& attrib,
                                           const std::vector<tinyobj::shape_t>& shapes,
                                           const std::vector<std::string>& materialNames)
    {
        std::vector<ShapeOutput> outputs;
        outputs.reserve(shapes.size());

        for (std::size_t s = 0; s < shapes.size(); ++s)
        {
            const auto& shape = shapes[s];
            ShapeOutput result;
            result.modelName = sanitizeName(shape.name);
            if (result.modelName.empty())
            {
                result.modelName = "Model_" + std::to_string(s);
            }

            size_t indexOffset = 0;
            for (size_t f = 0; f < shape.mesh.num_face_vertices.size(); ++f)
            {
                const int fv = shape.mesh.num_face_vertices[f];
                std::vector<tinyobj::index_t> faceIndices;
                faceIndices.reserve(static_cast<std::size_t>(fv));
                for (int v = 0; v < fv; ++v)
                {
                    faceIndices.push_back(shape.mesh.indices[indexOffset + static_cast<size_t>(v)]);
                }
                indexOffset += static_cast<size_t>(fv);

                const int materialIndex = shape.mesh.material_ids.empty()
                    ? -1
                    : shape.mesh.material_ids[f];

                std::string materialName = materialIndex >= 0 && materialIndex < static_cast<int>(materialNames.size())
                    ? materialNames[static_cast<std::size_t>(materialIndex)]
                    : "DefaultMaterial";

                if (fv < 3)
                {
                    continue;
                }

                // Triangle fan for polygons with more than 3 vertices
                for (int v = 1; v < fv - 1; ++v)
                {
                    auto tri = buildTriangle(
                        attrib,
                        faceIndices[0],
                        faceIndices[static_cast<std::size_t>(v)],
                        faceIndices[static_cast<std::size_t>(v + 1)],
                        materialName,
                        result.modelName
                    );
                    result.triangles.push_back(tri);
                }
            }

            outputs.push_back(std::move(result));
        }

        return outputs;
    }

    void writeScn(const fs::path& path,
                  const std::vector<MaterialData>& materials,
                  const std::vector<ShapeOutput>& shapes,
                  bool includeLight)
    {
        if (path.has_parent_path())
        {
            fs::create_directories(path.parent_path());
        }

        std::ofstream out(path);
        if (!out)
        {
            throw std::runtime_error("Cannot open output file: " + path.string());
        }

        out << std::fixed << std::setprecision(6);

        out << "Begin Material\n\n";
        for (const auto& mat : materials)
        {
            writeMaterial(out, mat);
        }
        out << "End\n\n";

        out << "Begin Model\n\n";
        for (const auto& shape : shapes)
        {
            out << "Model " << shape.modelName << '\n';
            out << "Translation 0 0 0\n\n";
            size_t triIndex = 0;
            for (const auto& tri : shape.triangles)
            {
                writeTriangle(out, tri, triIndex++);
            }
            out << '\n';
        }
        out << "End\n\n";

        if (includeLight)
        {
            out << "Begin Light\n\n";
            out << "Point AutoPointLight\n";
            out << "IRV 1.000000 1.000000 1.000000\n";
            out << "P 0 500 500\n";
            out << "\nEnd\n";
        }
    }

    void writeSplitOutputs(const fs::path& basePath,
                           const std::vector<MaterialData>& materials,
                           const std::vector<ShapeOutput>& shapes)
    {
        for (const auto& shape : shapes)
        {
            fs::path filePath = basePath;
            filePath += "_";
            filePath += shape.modelName;
            filePath += ".scn";

            std::vector<ShapeOutput> singleShape{ shape };
            writeScn(filePath, materials, singleShape, true);
        }
    }

    void printUsage()
    {
        std::cout
            << "Usage: ObjToScnConverter --input <file.obj> --output <file.scn> [options]\n"
            << "Options:\n"
            << "  --preset <name>          Apply tin/copper/carbon/iron preset (default keeps OBJ values).\n"
            << "  --split-output <prefix>  Additionally export per-shape SCN files using the prefix.\n"
            << "  --no-light               Do not emit default point light in the SCN file.\n";
    }
}

int main(int argc, char* argv[])
{
    if (argc < 5)
    {
        printUsage();
        return 1;
    }

    fs::path inputPath;
    fs::path outputPath;
    std::optional<std::string> presetName;
    std::optional<fs::path> splitPrefix;
    bool includeLight = true;

    for (int i = 1; i < argc; ++i)
    {
        std::string arg = argv[i];
        if (arg == "--input" && i + 1 < argc)
        {
            inputPath = fs::path(argv[++i]);
        }
        else if (arg == "--output" && i + 1 < argc)
        {
            outputPath = fs::path(argv[++i]);
        }
        else if (arg == "--preset" && i + 1 < argc)
        {
            presetName = std::string(argv[++i]);
        }
        else if (arg == "--split-output" && i + 1 < argc)
        {
            splitPrefix = fs::path(argv[++i]);
        }
        else if (arg == "--no-light")
        {
            includeLight = false;
        }
        else
        {
            std::cerr << "Unknown or incomplete argument: " << arg << "\n\n";
            printUsage();
            return 1;
        }
    }

    if (inputPath.empty() || outputPath.empty())
    {
        std::cerr << "Missing required --input/--output arguments.\n";
        printUsage();
        return 1;
    }

    if (!fs::exists(inputPath))
    {
        std::cerr << "Input file does not exist: " << inputPath << '\n';
        return 1;
    }

    tinyobj::attrib_t attrib;
    std::vector<tinyobj::shape_t> shapes;
    std::vector<tinyobj::material_t> materials;
    std::string warn;
    std::string err;

    const std::string inputStr = inputPath.string();
    const std::string mtlBaseStr = inputPath.has_parent_path() ? inputPath.parent_path().string() : std::string{};
    const char* mtlBase = mtlBaseStr.empty() ? nullptr : mtlBaseStr.c_str();

    const bool success = tinyobj::LoadObj(
        &attrib,
        &shapes,
        &materials,
        &warn,
        &err,
        inputStr.c_str(),
        mtlBase,
        true,
        true
    );

    if (!warn.empty())
    {
        std::cerr << "tinyobjloader warning: " << warn << '\n';
    }

    if (!success)
    {
        std::cerr << "Failed to load OBJ: " << err << '\n';
        return 1;
    }

    if (shapes.empty())
    {
        std::cerr << "OBJ has no shapes to convert.\n";
        return 1;
    }

    const auto presets = buildPresetTable();
    std::optional<Preset> presetOpt;
    if (presetName)
    {
        presetOpt = getPreset(presets, *presetName);
        if (!presetOpt)
        {
            std::cerr << "Unknown preset: " << *presetName << '\n';
            std::cerr << "Supported presets: tin, copper, carbon, iron.\n";
            return 1;
        }
    }

    std::vector<MaterialData> materialData;
    materialData.reserve(materials.size() + 1);
    std::vector<std::string> materialNames;
    materialNames.reserve(materials.size());

    for (size_t i = 0; i < materials.size(); ++i)
    {
        std::string name = sanitizeName(materials[i].name);
        if (name.empty())
        {
            name = "Material_" + std::to_string(i);
        }
        auto data = makeMaterialData(materials[i], name, presetOpt);
        materialNames.push_back(data.name);
        materialData.push_back(data);
    }

    if (materialData.empty())
    {
        materialData.push_back(makeDefaultMaterial("DefaultMaterial", presets, presetOpt));
        materialNames.push_back(materialData.back().name);
    }

    auto shapeOutputs = convertShapes(attrib, shapes, materialNames);

    try
    {
        writeScn(outputPath, materialData, shapeOutputs, includeLight);
    }
    catch (const std::exception& ex)
    {
        std::cerr << "Failed to write SCN: " << ex.what() << '\n';
        return 1;
    }

    if (splitPrefix)
    {
        try
        {
            writeSplitOutputs(*splitPrefix, materialData, shapeOutputs);
        }
        catch (const std::exception& ex)
        {
            std::cerr << "Failed to write split SCNs: " << ex.what() << '\n';
            return 1;
        }
    }

    std::cout << "Conversion completed: " << outputPath << '\n';
    if (splitPrefix)
    {
        std::cout << "Additional split files written with prefix: " << splitPrefix->string() << '\n';
    }
    return 0;
}
