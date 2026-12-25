/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef KOSTUDIOWETEDGEOPS_H
#define KOSTUDIOWETEDGEOPS_H

#include <algorithm>

#include <QString>

#include "KoCompositeOpBase.h"
#include "KoCompositeOpFunctions.h"
#include "KoCompositeOpGeneric.h"

const QString COMPOSITE_STUDIO_WATERCOLOR = "studio_watercolor_edge";
const QString COMPOSITE_STUDIO_INK_WASH = "studio_ink_wash_edge";
const QString COMPOSITE_STUDIO_PRINT = "studio_print_edge";
const QString COMPOSITE_STUDIO_NEON = "studio_neon";

/**
 * Blending modes for wet media, where pigment gathers along the edge of a
 * stroke while it dries.
 *
 * A brush in Clamp mode collects the whole stroke before it is blended with the
 * layer. The edge of that stroke is where its opacity falls from full to
 * nothing, so a curve over opacity is enough to find it: full opacity becomes
 * a thin body, the slope around it becomes a darker rim. A tip with a softer
 * edge has a wider rim. It costs one curve per pixel, no blurring, and works
 * while the stroke is being drawn.
 */
namespace KoStudioWetEdge
{
struct Watercolor {
    static constexpr float body = 0.40f;
    static constexpr float rim = 0.88f;
};
struct InkWash {
    static constexpr float body = 0.74f;
    static constexpr float rim = 1.0f;
};
struct Print {
    static constexpr float body = 0.88f;
    static constexpr float rim = 1.0f;
};

inline float step(float low, float high, float x)
{
    const float t = std::clamp((x - low) / (high - low), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// Opacity of the dried stroke where the wet one had opacity \p a. 0 stays 0.
template<class Paint>
inline float dry(float a)
{
    return step(0.0f, 0.28f, a) * (Paint::rim - (Paint::rim - Paint::body) * step(0.32f, 0.86f, a));
}
}

template<class T>
inline T cfStudioPlainPaint(T src, T dst)
{
    Q_UNUSED(dst);
    return src;
}

template<class Traits,
         typename Traits::channels_type blend(typename Traits::channels_type, typename Traits::channels_type),
         typename BlendingPolicy,
         class Paint>
class KoStudioWetEdgeOp
    : public KoCompositeOpBase<Traits, KoStudioWetEdgeOp<Traits, blend, BlendingPolicy, Paint>>
{
    typedef KoCompositeOpBase<Traits, KoStudioWetEdgeOp<Traits, blend, BlendingPolicy, Paint>> base_class;
    typedef KoCompositeOpGenericSC<Traits, blend, BlendingPolicy> blend_op;
    typedef typename Traits::channels_type channels_type;

public:
    KoStudioWetEdgeOp(const KoColorSpace *cs, const QString &id)
        : base_class(cs, id, KoCompositeOp::categoryMix())
    {
    }

    template<bool alphaLocked, bool allChannelFlags>
    inline static channels_type composeColorChannels(const channels_type *src, channels_type srcAlpha,
                                                     channels_type *dst, channels_type dstAlpha,
                                                     channels_type maskAlpha, channels_type opacity,
                                                     const QBitArray &channelFlags)
    {
        using namespace Arithmetic;
        // Selection and layer opacity come after drying: they don't make edges
        const channels_type dried = scale<channels_type>(KoStudioWetEdge::dry<Paint>(scale<float>(srcAlpha)));
        return blend_op::template composeColorChannels<alphaLocked, allChannelFlags>(
            src, dried, dst, dstAlpha, maskAlpha, opacity, channelFlags);
    }
};

/**
 * Glowing tubes. The opacity of the stroke again says how far from its middle
 * a pixel is: white in the middle, the paint's color around it, then a halo.
 * Lines that cross within one stroke keep their white core.
 */
template<class Traits, typename BlendingPolicy>
class KoStudioNeonOp : public KoCompositeOpBase<Traits, KoStudioNeonOp<Traits, BlendingPolicy>>
{
    typedef KoCompositeOpBase<Traits, KoStudioNeonOp<Traits, BlendingPolicy>> base_class;
    typedef typename Traits::channels_type channels_type;
    typedef KoCompositeOpGenericSC<Traits, &cfStudioPlainPaint<channels_type>, BlendingPolicy> blend_op;

public:
    KoStudioNeonOp(const KoColorSpace *cs, const QString &id)
        : base_class(cs, id, KoCompositeOp::categoryMix())
    {
    }

    template<bool alphaLocked, bool allChannelFlags>
    inline static channels_type composeColorChannels(const channels_type *src, channels_type srcAlpha,
                                                     channels_type *dst, channels_type dstAlpha,
                                                     channels_type maskAlpha, channels_type opacity,
                                                     const QBitArray &channelFlags)
    {
        using namespace Arithmetic;
        const float a = scale<float>(srcAlpha);
        const channels_type white = scale<channels_type>(KoStudioWetEdge::step(0.74f, 0.93f, a));
        const channels_type glow = scale<channels_type>(a * (0.55f + 0.45f * KoStudioWetEdge::step(0.35f, 0.7f, a)));

        channels_type light[Traits::channels_nb];
        for (qint32 i = 0; i < qint32(Traits::channels_nb); ++i) {
            light[i] = i == Traits::alpha_pos ? src[i]
                : BlendingPolicy::fromAdditiveSpace(
                      lerp(BlendingPolicy::toAdditiveSpace(src[i]), unitValue<channels_type>(), white));
        }
        return blend_op::template composeColorChannels<alphaLocked, allChannelFlags>(
            light, glow, dst, dstAlpha, maskAlpha, opacity, channelFlags);
    }
};

#endif // KOSTUDIOWETEDGEOPS_H
