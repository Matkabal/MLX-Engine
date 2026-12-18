#include "scene/systems/TransformSystem.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/Logger.h"
#include "ecs/Entity.h"

namespace scene
{
    namespace
    {
        // Classification of a node in the parent graph (Pass A).
        //
        // Ok:         the node's ancestor chain is cycle-free and every
        //             ancestor that participates in composition resolves to a
        //             live node (or is the node's own root). Composes normally.
        // Cycle:      the node's ancestor chain reaches a cycle, or is a
        //             cycle member itself. The world falls back to the node's
        //             own local matrix — deterministic, no stale composition.
        //             The parent reference is NOT rewritten (REQ-001/REQ-002).
        // DeadParent: the node's direct parent is not a live node with a
        //             TransformComponent (stale handle, destroyed entity, or
        //             entity without the component). The node falls back to
        //             its local matrix; descendants compose with that fallback
        //             (no dead dependency, REQ-003, invariant field 23).
        enum class NodeStatus : std::uint8_t
        {
            Pending,
            Cycle,
            DeadParent,
            Ok
        };

        // Reports a parent reference that cannot be used for composition
        // (cycle or dead/unresolvable parent). References are NOT rewritten:
        // the node falls back to its local matrix so no world ever depends on
        // a dead entity (REQ-002/REQ-003, invariant field 23).
        void LogInvalidParent(const char* reason, ecs::Entity entity, ecs::Entity parent)
        {
            const std::string message = std::string(reason) +
                                        "; entity=" + std::to_string(static_cast<unsigned long long>(entity)) +
                                        " parent=" + std::to_string(static_cast<unsigned long long>(parent));
            LOG_ERROR("TransformSystem", "Update", message);
        }
    }

    void TransformSystem::Update(ecs::ComponentSystem& components) const
    {
        auto* storage = components.TryGetStorage<TransformComponent>();
        if (!storage)
        {
            return;
        }

        const std::vector<ecs::Entity>& entities = storage->Entities();

        // Only live entities participate. Dead entries left by raw
        // EntityManager::Destroy() are ignored: the Scene layer re-parents
        // children on destroy, but the raw legacy path may keep stale ones
        // (the Scene::Update() path is clean; this is the defensive layer).
        //
        // The update is iterative (never recursive) so deep hierarchies are
        // safe (REQ-005; field 21 — the 2000-deep chain test justifies the
        // iterative rewrite). Composition follows the two-pass plan:
        //
        //   Pass A — classify every node (Ok / Cycle / DeadParent) by walking
        //            its parent chain with a memoized three-colour (White/Gray/
        //            Black) visit. The walk is bounded by the number of live
        //            nodes, so cyclic data cannot loop forever. While resolving
        //            a chain, the topmost ancestor is pushed first: the
        //            resulting `topo` vector is a valid parent-before-child
        //            topological order for Pass B.
        //
        //   Pass B — first every Cycle/DeadParent node falls back to its own
        //            local matrix (its parent reference is NOT rewritten);
        //            then only Ok nodes are composed in `topo` order:
        //            root  => world = local
        //            child => world = local * parent.world
        std::unordered_map<ecs::Entity, NodeStatus> status{};
        status.reserve(entities.size());
        std::vector<ecs::Entity> topo{};
        topo.reserve(entities.size());

        // Returns the classification of `node`, resolving its ancestor chain
        // first. `guard` is the current DFS path: reaching a node already on
        // the path is a cycle. Declared as std::function because the lambda
        // recurses through `self` (an `auto` lambda cannot reference itself
        // before its type is deduced).
        std::function<NodeStatus(ecs::Entity, std::vector<ecs::Entity>&)> Resolve;
        Resolve = [&](ecs::Entity node, std::vector<ecs::Entity>& guard) -> NodeStatus
        {
            const auto it = status.find(node);
            if (it != status.end() && it->second != NodeStatus::Pending)
            {
                return it->second;
            }

            const auto* nodeTransform = components.Get<TransformComponent>(node);
            const ecs::Entity parent = nodeTransform ? nodeTransform->parent : ecs::kInvalidEntity;

            // Dead/unresolvable direct parent: this node falls back to local
            // (no composition through a dead entity). The parent reference is
            // NOT rewritten; a diagnostic is logged once per node.
            if (parent != ecs::kInvalidEntity && !components.Has<TransformComponent>(parent))
            {
                status[node] = NodeStatus::DeadParent;
                LogInvalidParent("dead/unresolvable parent", node, parent);
                return NodeStatus::DeadParent;
            }

            // Self-parent: direct cycle (REQ-001/REQ-002, TEST-004(a)).
            if (parent == node)
            {
                status[node] = NodeStatus::Cycle;
                LogInvalidParent("cycle (self-parent)", node, parent);
                return NodeStatus::Cycle;
            }

            // Guard against an indirect cycle: if the parent is already on the
            // current DFS path, this node closes a cycle. Every node on the
            // path from `parent` down to the cycle head is a cycle member and
            // inherits Cycle (cycle status propagates down to descendants).
            for (const ecs::Entity pathNode : guard)
            {
                if (pathNode == parent)
                {
                    for (ecs::Entity guardNode : guard)
                    {
                        if (guardNode == parent)
                        {
                            break;
                        }
                        status[guardNode] = NodeStatus::Cycle;
                        LogInvalidParent("cycle", guardNode,
                                         components.Get<TransformComponent>(guardNode)->parent);
                    }
                    status[node] = NodeStatus::Cycle;
                    LogInvalidParent("cycle", node, parent);
                    return NodeStatus::Cycle;
                }
            }

            // Root node: no parent to resolve.
            if (parent == ecs::kInvalidEntity)
            {
                status[node] = NodeStatus::Ok;
                topo.push_back(node);
                return NodeStatus::Ok;
            }

            // Recurse up the chain. Mark Gray while the parent chain is being
            // resolved (the node is on the current path).
            guard.push_back(node);
            const NodeStatus parentStatus = Resolve(parent, guard);
            guard.pop_back();

            if (parentStatus == NodeStatus::Cycle)
            {
                // Cycle status propagates down: a node whose chain enters a
                // cycle cannot compose, its world falls back to local.
                status[node] = NodeStatus::Cycle;
                return NodeStatus::Cycle;
            }

            if (parentStatus == NodeStatus::DeadParent)
            {
                // The direct parent has no Transform (dead/stale handle). Its
                // fallback is the node's own local matrix: this node composes
                // world = local (parent has no world to read). The node is still
                // recorded as Ok so its own descendants can compose with this
                // node's world in topo order — the dead dependency does not
                // leak past one hop (no cycle through a dead parent).
                guard.push_back(node);
                status[node] = NodeStatus::Ok;
                topo.push_back(node);
                return NodeStatus::Ok;
            }

            // Ok chain: record this node after its parent (topological order).
            status[node] = NodeStatus::Ok;
            topo.push_back(node);
            return NodeStatus::Ok;
        };

        for (const ecs::Entity node : entities)
        {
            const auto it = status.find(node);
            if (it != status.end() && it->second != NodeStatus::Pending)
            {
                continue;
            }
            // Skip nodes left dead by a raw destroy; they are never composed.
            if (!components.Has<TransformComponent>(node))
            {
                continue;
            }
            std::vector<ecs::Entity> guard{};
            Resolve(node, guard);
        }

        // Pass B1: Cycle/DeadParent nodes fall back to their local matrix as
        // world. Their parent reference is NOT rewritten (REQ-001/REQ-002), and
        // the ERROR diagnostics were emitted during Pass A. No stale composition
        // occurs (invariant field 23).
        for (const auto& [node, nodeStatus] : status)
        {
            if (nodeStatus == NodeStatus::Cycle || nodeStatus == NodeStatus::DeadParent)
            {
                if (auto* t = components.Get<TransformComponent>(node))
                {
                    t->world = t->local.ToMatrix();
                }
            }
        }

        // Pass B2: compose Ok nodes in topological order (parent before child).
        for (const ecs::Entity node : topo)
        {
            auto* t = components.Get<TransformComponent>(node);
            if (!t)
            {
                continue;
            }

            const math::Mat4 local = t->local.ToMatrix();
            if (t->parent == ecs::kInvalidEntity)
            {
                t->world = local; // root: world == local
                continue;
            }

            // Direct parent: for a DeadParent node the parent has no Transform
            // at all (no world to read), so the parent's fallback is the node's
            // own local matrix; for an Ok parent its world was already
            // composed in topo order above.
            const auto* parentTransform = components.Get<TransformComponent>(t->parent);
            t->world = parentTransform ? math::Multiply(local, parentTransform->world) : local;
        }
    }
}
