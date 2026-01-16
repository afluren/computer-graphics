#pragma once
#ifndef __PHOTON_KDTREE_HPP__
#define __PHOTON_KDTREE_HPP__

#include "geometry/vec.hpp"
#include <vector>
#include <memory>
#include <functional>

namespace PhotonMapping
{
    struct Photon;

    /**
     * 针对光子图的KDTree，用于半径查询/近邻搜索
     */
    class PhotonKDTree
    {
    public:
        using Photons = std::vector<Photon>;

        PhotonKDTree() = default;
        explicit PhotonKDTree(const Photons &photons) { build(photons); }
        ~PhotonKDTree() = default;

        void build(const Photons &photons);
        bool empty() const { return !root; }

        /**
         * 半径查询，回调所有在半径内的光子
         * @param center 查询中心
         * @param radius 查询半径
         * @param cb     回调函数，入参为Photon引用
         */
        void radiusSearch(const NRenderer::Vec3 &center, float radius,
                          const std::function<void(const Photon &)> &cb) const;

    private:
        struct AABB
        {
            NRenderer::Vec3 min;
            NRenderer::Vec3 max;
            AABB();
            void expand(const NRenderer::Vec3 &p);
            void expand(const AABB &other);
            bool intersectSphere(const NRenderer::Vec3 &c, float r2) const;
        };

        struct Node
        {
            AABB bounds;
            std::unique_ptr<Node> left;
            std::unique_ptr<Node> right;
            std::vector<int> indices; // 对应 photons 数组的索引
            bool isLeaf() const { return !left && !right; }
        };

        const Photons *photonsPtr = nullptr;
        std::unique_ptr<Node> root;
        int leafCapacity = 16;

        std::unique_ptr<Node> buildRecursive(std::vector<int> &idx, int depth);
        void radiusSearchNode(const Node *node, const NRenderer::Vec3 &center, float r2,
                              const std::function<void(const Photon &)> &cb) const;
    };
}

#endif
