// Copyright (c) Wojciech Figat. All rights reserved.

#pragma once

#include <Runtime/Core/Types/Collections/ListExtensions.h>
#include <Runtime/Core/Types/Strings/String.h>

namespace SE
{
    /// <summary>
    /// Helper class used to map model nodes/bones from one skeleton into another. Useful for animation retargeting.
    /// </summary>
    template<typename T>
    class SkeletonMapping
    {
    public:
        typedef List<T> Items;

    public:
        /// <summary>
        /// The amount of the nodes (from the source skeleton).
        /// </summary>
        int32 Size;

        /// <summary>
        /// The node mapping from source to target skeletons.
        /// </summary>
        List<int32> SourceToTarget;

        /// <summary>
        /// A round-trip through TargetToSource[SourceToTarget[i]] so that we know easily what nodes are remapped in source skeleton side.
        /// </summary>
        List<int32> SourceToSource;

    public:
        /// <summary>
        /// Initializes a new instance of the <see cref="SkeletonMapping"/> class.
        /// </summary>
        /// <param name="sourceSkeleton">The source model skeleton.</param>
        /// <param name="pTargetSkeleton">The target skeleton. May be null to disable nodes mapping.</param>
        SkeletonMapping(const Items& sourceSkeleton, const Items* pTargetSkeleton)
        {
            Size = sourceSkeleton.Count();
            SourceToTarget.Resize(Size); // model => skeleton mapping
            SourceToSource.Resize(Size); // model => model mapping

            if (pTargetSkeleton == nullptr)
            {
                // No skeleton, we can compact everything
                for (int i = 0; i < Size; i++)
                {
                    // Map everything to the root node
                    SourceToTarget[i] = 0;
                    SourceToSource[i] = 0;
                }
                return;
            }

            List<int32> targetToSource;
            targetToSource.Resize(Size); // skeleton => model mapping
            for (int32 i = 0; i < Size; i++)
                targetToSource[i] = -1;

            // Build mapping from model to actual skeleton
            for (int32 modelIndex = 0; modelIndex < Size; modelIndex++)
            {
                auto node = sourceSkeleton[modelIndex];
                const auto parentModelIndex = node.ParentIndex;

                // Find matching node in skeleton (or map to best parent)
                const Function<bool(const T&)> f = [node](const T& x) -> bool
                {
                    return x.Name == node.Name;
                };
                const auto skeletonIndex = ListExtensions::IndexOf(*pTargetSkeleton, f);
                if (skeletonIndex == -1)
                {
                    // Nothing match, remap to parent node
                    SourceToTarget[modelIndex] = parentModelIndex != -1 ? SourceToTarget[parentModelIndex] : 0;
                    continue;
                }

                // Name match
                SourceToTarget[modelIndex] = skeletonIndex;
                targetToSource[skeletonIndex] = modelIndex;
            }
            for (int32 modelIndex = 0; modelIndex < Size; modelIndex++)
            {
                SourceToSource[modelIndex] = targetToSource[SourceToTarget[modelIndex]];
            }
        }

        /// <summary>
        /// Finalizes an instance of the <see cref="SkeletonMapping"/> class.
        /// </summary>
        ~SkeletonMapping()
        {
        }
    };
} // namespace SE
