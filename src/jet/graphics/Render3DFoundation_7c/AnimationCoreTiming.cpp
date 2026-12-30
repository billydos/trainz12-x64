#include "AnimationCore.h"

#include "../../core/KernelStandard_7c/X87.h"
#include <cmath>

namespace Jet {
namespace {

constexpr char source[] = "C:/src/trainz/candidate/ts12_sp1/Jet/Src/Jet/Render3DFoundation/AnimationModifier.cpp";
Profile::Info updateInfo = {"AnimationModifier::Update", source, 0, 0, -1, 0x80000000, 0, 0};
Profile::Info influenceInfo = {"AnimationModifier::UpdateInfluence", source, 0, 0, -1, 0x80000000, 0, 0};

// The original rounds frame - 0.5 to float before FISTP. A truncating cast or
// floor(frame) is different at odd integral frames in the default rounding mode.
int RoundFrame(float value)
{
#if defined(_M_IX86)
    int result;
    __asm {
        fld value
        fistp result
    }
    return result;
#else
    return static_cast<int>(std::nearbyint(value));
#endif
}

// The display can switch x87 precision to single without changing SSE arithmetic.
// Keep the quotient and the subsequent scale in the caller's x87 mode.
double Ratio(double numerator, double denominator, float scale = 1)
{
#if defined(_M_IX86)
    double result;
    __asm {
        fld numerator
        fdiv denominator
        fmul scale
        fstp result
    }
    return result;
#else
    return numerator / denominator * scale;
#endif
}

float Advance(float progress, float rate, float speed, float dt, unsigned long frames)
{
#if defined(_M_IX86)
    const double span = frames - 1;
    __asm {
        fld rate
        fmul speed
        fmul dt
        fdiv span
        fadd progress
        fstp progress
    }
    return progress;
#else
    return static_cast<float>(static_cast<double>(rate) * speed * dt / (frames - 1) + progress);
#endif
}

double FrameProgress(unsigned long frame, unsigned long count)
{
    if (frame >= count) frame = count - 1;
    return Ratio(frame, count - 1);
}

double __cdecl AnimationFrame(const AnimationModifier* self)
{
    const double span = self->GetTotalFrames() - 1;
    const float progress = self->GetProgress();
#if defined(_M_IX86)
    double frame;
    __asm {
        fld span
        fmul progress
        fstp frame
    }
    return frame;
#else
    return span * progress;
#endif
}

}  // namespace

double __cdecl AnimationSpeed(const AnimationModifier* self)
{
    double result = self->speed;
    if (self->flags & AnimationModifier::DistanceSpeed) {
        if (self->totalTime < 0x1p-23f) return 1;
        result = Ratio(self->totalDistance, self->totalTime, self->speed);
    }
    return self->speed < 0 ? -result : result;
}

double __cdecl AnimationCycleTime(const AnimationModifier* self)
{
    if (self->speed > 0) return Ratio(self->totalTime, self->speed);
    if (self->speed < 0) return -Ratio(self->totalTime, self->speed);
    return 0;
}

#if defined(_M_IX86)
// Float exports, but all three leave the arithmetic result unrounded in ST(0).
__declspec(naked) float __cdecl AnimationModifier::GetCurrentFrame() const { __asm jmp AnimationFrame }
__declspec(naked) float __cdecl AnimationModifier::GetSpeed() const { __asm jmp AnimationSpeed }
__declspec(naked) float __cdecl AnimationModifier::GetCycleTime() const { __asm jmp AnimationCycleTime }
#else
float __cdecl AnimationModifier::GetCurrentFrame() const { return static_cast<float>(AnimationFrame(this)); }
float __cdecl AnimationModifier::GetSpeed() const { return static_cast<float>(AnimationSpeed(this)); }
float __cdecl AnimationModifier::GetCycleTime() const { return static_cast<float>(AnimationCycleTime(this)); }
#endif

float __cdecl AnimationModifier::GetDefaultSpeed() const { return defaultSpeed; }
void __cdecl AnimationModifier::SetDefaultSpeed(float value) { defaultSpeed = value; }
float __cdecl AnimationModifier::GetTotalTime() const { return totalTime; }
void __cdecl AnimationModifier::SetTotalTime(float value) { totalTime = value; }
float __cdecl AnimationModifier::GetTotalDistance() const { return totalDistance; }
void __cdecl AnimationModifier::SetTotalDistance(float value) { totalDistance = value; }
unsigned long __cdecl AnimationModifier::GetTotalFrames() const { return totalFrames; }
void __cdecl AnimationModifier::SetTotalFrames(unsigned long value) { totalFrames = value; }
unsigned long __cdecl AnimationModifier::GetFlags() const { return flags; }
bool __cdecl AnimationModifier::GetFlag(unsigned long mask) const { return (flags & mask) == mask; }

void __cdecl AnimationModifier::SetFlag(unsigned long mask, bool value)
{
    SetFlags(value ? flags | mask : flags & ~mask);
}

void __cdecl AnimationModifier::SetFlags(unsigned long value)
{
    if ((flags ^ value) & Reverse) {
        if (value & Reverse) {
            if (speed > 0) speed = -speed;
            if (progress < 0) progress = 1;
            progressEnd = 0;
        } else {
            if (speed < 0) speed = -speed;
            if (progress >= 1) progress = 0;
            progressEnd = 1;
        }
    }
    flags = value;
}

void __cdecl AnimationModifier::SetSpeed(float value)
{
    if ((flags & Reverse) ? value > 0 : value < 0) value = -value;
    if (std::fabs(value) >= 10000) value = value < 0 ? -1000.0f : 1000.0f;
    if (flags & DistanceSpeed) {
        if (totalDistance != 0) speed = (totalTime / totalDistance) * value;
        else speed = value < 0 ? -1.0f : 1.0f;
    } else {
        speed = value;
    }
    if (value != 0) playing = true;
}

void __cdecl AnimationModifier::SetCurrentFrame(unsigned long frame)
{
    const double value = FrameProgress(frame, totalFrames);
    if (value != progress) Seek(static_cast<float>(value));
}
void __cdecl AnimationModifier::SetLastFrame(unsigned long frame)
{
    progressEnd = static_cast<float>(FrameProgress(frame, totalFrames));
}
float __cdecl AnimationModifier::GetProgress() const { return progress; }
float __cdecl AnimationModifier::GetProgressEnd() const { return progressEnd; }
void __cdecl AnimationModifier::SetProgressEnd(float value) { progressEnd = value; }
void __cdecl AnimationModifier::SetProgress(float value)
{
    if (value != progress) Seek(value);
}
void __cdecl AnimationModifier::SetProgressWithEvents(float value)
{
    if (value == progress) return;
    progress = value;
    playing = true;
}
void AnimationModifier::Seek(float value)
{
    progress = value;
    playing = true;
    UpdateFromFrame();
    previousFrame = fromFrame;
}

unsigned long __cdecl AnimationModifier::GetMaxFrame() const { return totalFrames - ((flags & Loop) ? 2 : 1); }
unsigned long AnimationModifier::EndFrame() const
{
    if (progressEnd == 1) return GetMaxFrame();
    const double span = GetMaxFrame();
#if defined(_M_IX86)
    const float end = progressEnd, half = 0.5f;
    float frame;
    __asm {
        fld span
        fmul end
        fsub half
        fstp frame
    }
    return RoundFrame(frame);
#else
    return RoundFrame(static_cast<float>(span * progressEnd - 0.5));
#endif
}
unsigned long __cdecl AnimationModifier::GetFirstFrame() const { return flags & Reverse ? EndFrame() : 0; }
unsigned long __cdecl AnimationModifier::GetFinalFrame() const { return flags & Reverse ? 0 : EndFrame(); }
unsigned long __cdecl AnimationModifier::GetPreviousFrame(unsigned long frame) const
{
    if (frame == GetFirstFrame()) return flags & Loop ? GetFinalFrame() : frame;
    return flags & Reverse ? frame + 1 : frame - 1;
}
unsigned long __cdecl AnimationModifier::GetNextFrame(unsigned long frame) const
{
    if (frame == GetFinalFrame()) return flags & Loop ? GetFirstFrame() : frame;
    return flags & Reverse ? frame - 1 : frame + 1;
}

void __cdecl AnimationModifier::UpdateFromFrame()
{
    const float frame = static_cast<float>(AnimationFrame(this));
    const int low = RoundFrame(frame - 0.5f);
    auto high = static_cast<unsigned long>(static_cast<long long>(static_cast<double>(frame) + 1));
    if (flags & Loop) {
        if (high >= totalFrames - 1) high -= totalFrames - 1;
    } else if (high >= totalFrames) {
        high = totalFrames - 1;
    }
    fraction = frame - static_cast<float>(low);
    if (flags & Reverse) {
        fromFrame = high;
        toFrame = low;
        fraction = 1 - fraction;
    } else {
        fromFrame = low;
        toFrame = high;
    }
}

float __cdecl AnimationModifier::GetInfluence(const PString&) const { return influence; }
float __cdecl AnimationModifier::GetInfluenceLimit(const PString&) const { return influenceLimit; }
float __cdecl AnimationModifier::GetInfluenceInTime(const PString&) const { return influenceInTime; }
float __cdecl AnimationModifier::GetInfluenceOutTime(const PString&) const { return influenceOutTime; }
void __cdecl AnimationModifier::SetInfluence(const PString&, float value) { influence = value; }
void __cdecl AnimationModifier::SetInfluenceLimit(const PString&, float value) { influenceLimit = value; }
void __cdecl AnimationModifier::SetInfluenceInTime(const PString&, float value) { influenceInTime = value; }
void __cdecl AnimationModifier::SetInfluenceOutTime(const PString&, float value) { influenceOutTime = value; }

void __cdecl AnimationModifier::UpdateInfluence()
{
    Profile profile(&influenceInfo);
    const float magnitude = std::fabs(speed);
    const float cycle = magnitude > 0 ? totalTime / magnitude : (elapsed > 0 ? elapsed * 10 : totalTime);
    if (!(flags & Loop)) {
        const bool after = (flags & FadeAfterEnd) != 0;
        const float delta = after ? elapsed - cycle : cycle - elapsed;
        if (after ? delta > influenceOutTime : elapsed > cycle) {
            if (flags & KeepOnCompletion) {
                if (after) speed = 0;
                SendCompletionEvent();
            } else {
                SetComplete(true);
            }
            return;
        }
        if (influenceOutTime != 0 && (after ? !(delta < 0) : !(delta > influenceOutTime))) {
            if (!after && influenceLimit == 1 && !reachedLimit) {
                influence = 1;
                reachedLimit = true;
            } else {
                const float fade = (influenceLimit / influenceOutTime) * delta;
                influence = after ? influenceLimit - fade : fade;
            }
            return;
        }
    }
    if (influenceInTime != 0 && !(elapsed > influenceInTime)) {
        influence = (influenceLimit / influenceInTime) * elapsed;
    } else {
        X87Copy(influence, influenceLimit);
        if (!(flags & (Loop | FadeAfterEnd)) && influenceLimit == 1) reachedLimit = true;
    }
}

Modifier::Result __cdecl AnimationModifier::Update(float dt)
{
    Profile profile(&updateInfo);
    if (flags & Paused) return 0;
    elapsed += dt;
    if (!playing) return 0;
    if (speed == 0) playing = false;
    // Modifier's completion bit is private and has no accessor in RenderSystem.
    const auto complete = reinterpret_cast<const unsigned char*>(this)[sizeof(Modifier) - 8] & 1;
    if (!(flags & KeepOnCompletion) && complete) {
        SendCompletionEvent();
        return 3;
    }
    if (totalFrames > 1) progress = Advance(progress, defaultSpeed, speed, dt, totalFrames);
    int loops = 0;
    if (flags & Loop) {
        if (progress >= 1 || progress < 0) {
            const double whole = std::floor(static_cast<double>(progress));
            progress = static_cast<float>(progress - whole);
            loops = static_cast<int>(std::fabs(whole));
            if (loops > 10) loops = 10;
        }
    } else if ((flags & Reverse) ? progressEnd > progress : progress > progressEnd) {
        progress = flags & Reverse ? 0.0f : 1.0f;
        loops = 1;
    }
    UpdateInfluence();
    UpdateFromFrame();
    ProcessEvents(previousFrame, fromFrame, loops);
    previousFrame = fromFrame;
    return 0;
}

}  // namespace Jet
