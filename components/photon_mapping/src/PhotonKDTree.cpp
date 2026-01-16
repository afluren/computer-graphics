#include "PhotonKDTree.hpp"
#include "PhotonMappingRenderer.hpp" // 获取 Photon 定义

#include <algorithm>
#include <cfloat>
#include <cstddef>
#include "glm/glm.hpp"

namespace PhotonMapping
{
    PhotonKDTree::AABB::AABB()
    {
        min = NRenderer::Vec3{FLT_MAX};
        max = NRenderer::Vec3{-FLT_MAX};
    }

    void PhotonKDTree::AABB::expand(const NRenderer::Vec3 &p)
    {
        min = glm::min(min, p);
        max = glm::max(max, p);
    }

    void PhotonKDTree::AABB::expand(const AABB &other)
    {
        min = glm::min(min, other.min);
        max = glm::max(max, other.max);
    }

    bool PhotonKDTree::AABB::intersectSphere(const NRenderer::Vec3 &c, float r2) const
    {
        float dist2 = 0.f;
        for (int i = 0; i < 3; ++i)
        {
            float v = c[i];
            if (v < min[i])
                dist2 += (min[i] - v) * (min[i] - v);
            else if (v > max[i])
                dist2 += (v - max[i]) * (v - max[i]);
        }
        return dist2 <= r2;
    }

    void PhotonKDTree::build(const Photons &photons)
    {
        photonsPtr = &photons;
        std::vector<int> indices(static_cast<int>(photons.size()));
        for (int i = 0; i < static_cast<int>(photons.size()); ++i)
        {
            indices[static_cast<size_t>(i)] = i;
        }
        root = buildRecursive(indices, 0);
    }

    std::unique_ptr<PhotonKDTree::Node> PhotonKDTree::buildRecursive(std::vector<int> &idx, int depth)
    {
        if (idx.empty())
            return nullptr;

        auto node = std::make_unique<Node>();
        for (std::size_t k = 0; k < idx.size(); ++k)
        {
            int id = idx[k];
            node->bounds.expand((*photonsPtr)[static_cast<size_t>(id)].position);
        }

        if (static_cast<int>(idx.size()) <= leafCapacity)
        {
            node->indices = idx;
            return node;
        }

        NRenderer::Vec3 extent = node->bounds.max - node->bounds.min;
        int axis = 0;
        if (extent.y > extent.x && extent.y >= extent.z)
            axis = 1;
        else if (extent.z > extent.x && extent.z >= extent.y)
            axis = 2;

        size_t mid = idx.size() / 2;
        std::nth_element(idx.begin(), idx.begin() + mid, idx.end(),
                         [&](int a, int b)
                         {
                             return (*photonsPtr)[static_cast<size_t>(a)].position[axis] <
                                    (*photonsPtr)[static_cast<size_t>(b)].position[axis];
                         });

        std::vector<int> leftIdx(idx.begin(), idx.begin() + mid);
        std::vector<int> rightIdx(idx.begin() + mid, idx.end());

        node->left = buildRecursive(leftIdx, depth + 1);
        node->right = buildRecursive(rightIdx, depth + 1);
        return node;
    }

    void PhotonKDTree::radiusSearch(const NRenderer::Vec3 &center, float radius,
                                    const std::function<void(const Photon &)> &cb) const
    {
        if (!root)
            return;
        float r2 = radius * radius;
        radiusSearchNode(root.get(), center, r2, cb);
    }

    void PhotonKDTree::radiusSearchNode(const Node *node, const NRenderer::Vec3 &center, float r2,
                                        const std::function<void(const Photon &)> &cb) const
    {
        if (!node || !node->bounds.intersectSphere(center, r2))
            return;

        if (node->isLeaf())
        {
            for (int idx : node->indices)
            {
                const auto &p = (*photonsPtr)[static_cast<size_t>(idx)];
                NRenderer::Vec3 diff = p.position - center;
                float dist2 = glm::dot(diff, diff);
                if (dist2 <= r2)
                    cb(p);
            }
            return;
        }

        radiusSearchNode(node->left.get(), center, r2, cb);
        radiusSearchNode(node->right.get(), center, r2, cb);
    }
}
