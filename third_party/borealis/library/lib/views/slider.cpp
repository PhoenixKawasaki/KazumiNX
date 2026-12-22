/*
    Copyright 2021 XITRIX

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

#include <borealis/core/application.hpp>
#include <borealis/core/touch/pan_gesture.hpp>
#include <borealis/core/util.hpp>
#include <borealis/views/slider.hpp>
#include <algorithm>
#include <cmath>

namespace brls
{

Slider::Slider()
{
    line      = new Rectangle();
    lineEmpty = new Rectangle();
    pointer   = new Rectangle();

    line->detach();
    lineEmpty->detach();
    pointer->detach();

    addView(pointer);
    addView(line);
    addView(lineEmpty);

    setHeight(34);

    line->setHeight(6);
    line->setCornerRadius(0.0f);

    lineEmpty->setHeight(6);
    lineEmpty->setCornerRadius(0.0f);

    pointer->setHeight(28);
    pointer->setWidth(22);
    pointer->setCornerRadius(0);
    pointer->setHighlightCornerRadius(0);
    pointer->setBorderThickness(3);
    pointer->setShadowType(ShadowType::GENERIC);
    pointer->setShadowVisibility(false);
    pointer->setFocusable(true);

    Theme theme = Application::getTheme();
    pointer->setColor(theme["brls/slider/pointer_color"]);
    pointer->setBorderColor(theme["brls/slider/pointer_border_color"]);

    line->setColor(theme["brls/slider/line_filled"]);
    lineEmpty->setColor(theme["brls/slider/line_empty"]);

    pointer->registerAction(
        "Right Click Blocker", BUTTON_NAV_RIGHT, [](View* view)
        { return true; },
        true, true, SOUND_NONE);

    pointer->registerAction(
        "Right Click Blocker", BUTTON_NAV_LEFT, [](View* view)
        { return true; },
        true, true, SOUND_NONE);

    pointer->registerAction(
        "A Button Click Blocker", BUTTON_A, [](View* view)
        { return true; },
        true, false, SOUND_NONE);

    pointer->addGestureRecognizer(new PanGestureRecognizer([this](PanGestureStatus status, Sound* soundToPlay)
        {
        Application::giveFocus(pointer);

        static float lastProgress = progress;

        if (status.state == GestureState::UNSURE)
        {
            *soundToPlay = SOUND_FOCUS_CHANGE;
            return;
        }

        else if (status.state == GestureState::INTERRUPTED || status.state == GestureState::FAILED)
        {
            *soundToPlay = SOUND_TOUCH_UNFOCUS;
            return;
        }

        else if (status.state == GestureState::START)
        {
            lastProgress = progress;
        }

        float paddingWidth = getWidth() - pointer->getWidth();
        float delta        = status.position.x - status.startPosition.x;

        setProgress(lastProgress + delta / paddingWidth);

        if (status.state == GestureState::END)
            Application::getPlatform()->getAudioPlayer()->play(SOUND_SLIDER_RELEASE); },
        PanAxis::HORIZONTAL));

    progress = 0.33f;
}

void Slider::onLayout()
{
    Box::onLayout();
    updateUI();
}

View* Slider::getDefaultFocus()
{
    return pointer;
}

void Slider::draw(NVGcontext* vg, float x, float y, float width, float height, Style style, FrameContext* ctx)
{
    buttonsProcessing();
    Box::draw(vg, x, y, width, height, style, ctx);
}

void Slider::buttonsProcessing()
{
    if (pointer->isFocused())
    {
        auto& state        = Application::getControllerState();
        static bool repeat = false;

        if (state.buttons[BUTTON_NAV_RIGHT] && state.buttons[BUTTON_NAV_LEFT])
            return;

        if (state.buttons[BUTTON_NAV_RIGHT])
        {
            setProgress(progress += step / Application::getFPS());
            if (progress >= 1 && !repeat)
            {
                repeat = true;
                pointer->shakeHighlight(FocusDirection::RIGHT);
                Application::getAudioPlayer()->play(SOUND_FOCUS_ERROR);
            }
        }

        if (state.buttons[BUTTON_NAV_LEFT])
        {
            setProgress(progress -= step / Application::getFPS());
            if (progress <= 0 && !repeat)
            {
                repeat = true;
                pointer->shakeHighlight(FocusDirection::LEFT);
                Application::getAudioPlayer()->play(SOUND_FOCUS_ERROR);
            }
        }

        if ((!state.buttons[BUTTON_NAV_RIGHT] && !state.buttons[BUTTON_NAV_LEFT]) || (progress > 0.01f && progress < 0.99f))
        {
            repeat = false;
        }
    }
}

void Slider::setProgress(float progress)
{
    static int lastProgressTicker = this->progress * 10;

    this->progress = progress;

    if (this->progress < 0)
        this->progress = 0;

    if (this->progress > 1)
        this->progress = 1;

    if (lastProgressTicker != (int)(this->progress * 10))
    {
        lastProgressTicker = this->progress * 10;
        Application::getAudioPlayer()->play(SOUND_SLIDER_TICK);
    }

    progressEvent.fire(this->progress);
    updateUI();
}

void Slider::updateUI()
{
    float paddingWidth   = getWidth() - pointer->getWidth();
    float lineStart      = pointer->getWidth() / 2;
    float lineStartWidth = paddingWidth * progress;
    float lineEnd        = paddingWidth * progress + pointer->getWidth() / 2;
    float lineEndWidth   = paddingWidth * (1 - progress);
    float lineYPos       = getHeight() / 2 - line->getHeight() / 2;

    line->setDetachedPosition(lineStart, lineYPos);
    line->setWidth(lineStartWidth);

    lineEmpty->setDetachedPosition(round(lineEnd), lineYPos);
    lineEmpty->setWidth(lineEndWidth);

    pointer->setDetachedPosition(lineEnd - pointer->getWidth() / 2, getHeight() / 2 - pointer->getHeight() / 2);
}

float Slider::getProgress()
{
    return progress;
}

Event<float>* Slider::getProgressEvent()
{
    return &progressEvent;
}

void Slider::setStep(float step)
{
    this->step = step;
}

void Slider::setPointerSize(float size)
{
    this->pointer->setWidth(size);
    this->pointer->setHeight(size);
    this->updateUI();
}

View* Slider::create()
{
    return new Slider();
}

RangeSlider::RangeSlider()
{
    line = new Rectangle();
    lineEmpty = new Rectangle();
    lowThumb = new Rectangle();
    highThumb = new Rectangle();
    for (Rectangle* rect : {line, lineEmpty, lowThumb, highThumb}) rect->detach();
    // Draw order follows insertion in reverse: thumbnails on top, then the
    // accent-selected range, then the neutral full track underneath.
    addView(lowThumb);
    addView(highThumb);
    addView(line);
    addView(lineEmpty);
    setHeight(32);
    Theme theme = Application::getTheme();
    for (Rectangle* rect : {line, lineEmpty}) {
        rect->setHeight(5);
        rect->setCornerRadius(0.0f);
    }
    lineEmpty->setColor(theme["brls/slider/line_empty"]);
    line->setColor(theme["brls/slider/line_filled"]);
    for (Rectangle* thumb : {lowThumb, highThumb}) {
        thumb->setHeight(22);
        thumb->setWidth(16);
        thumb->setCornerRadius(0.0f);
        thumb->setHighlightCornerRadius(0.0f);
        thumb->setColor(theme["brls/slider/line_filled"]);
        thumb->setBorderColor(theme["brls/slider/pointer_border_color"]);
        thumb->setBorderThickness(2);
        thumb->setFocusable(true);
        thumb->setShadowVisibility(false);
        thumb->registerAction("Range left", BUTTON_NAV_LEFT,
            [](View*) { return true; }, true, true, SOUND_NONE);
        thumb->registerAction("Range right", BUTTON_NAV_RIGHT,
            [](View*) { return true; }, true, true, SOUND_NONE);
    }
    // Horizontal buttons adjust the focused thumb; A switches which endpoint
    // is active so both sides are reachable using only a controller.
    lowThumb->registerAction("Switch range endpoint", BUTTON_A,
        [this](View*) { Application::giveFocus(highThumb); return true; }, true, false, SOUND_NONE);
    highThumb->registerAction("Switch range endpoint", BUTTON_A,
        [this](View*) { Application::giveFocus(lowThumb); return true; }, true, false, SOUND_NONE);
    auto attachDrag = [this](Rectangle* thumb, bool lower) {
        thumb->addGestureRecognizer(new PanGestureRecognizer(
            [this, lower, thumb](PanGestureStatus status, Sound* sound) {
                if (status.state == GestureState::UNSURE) {
                    *sound = SOUND_FOCUS_CHANGE;
                    return;
                }
                if (status.state == GestureState::INTERRUPTED ||
                    status.state == GestureState::FAILED) {
                    *sound = SOUND_TOUCH_UNFOCUS;
                    return;
                }
                Application::giveFocus(lower ? lowThumb : highThumb);
                if (status.state == GestureState::START) {
                    dragStartProgress = lower ? lowProgress : highProgress;
                }
                const float paddingWidth = getWidth() - thumb->getWidth();
                if (!(paddingWidth > 0.0f)) return;
                const float next = dragStartProgress +
                    (status.position.x - status.startPosition.x) / paddingWidth;
                if (lower) setRange(next, highProgress);
                else setRange(lowProgress, next);
                if (status.state == GestureState::END)
                    Application::getPlatform()->getAudioPlayer()->play(SOUND_SLIDER_RELEASE);
            }, PanAxis::HORIZONTAL));
    };
    attachDrag(lowThumb, true);
    attachDrag(highThumb, false);
}

void RangeSlider::onLayout()
{
    Box::onLayout();
    updateUI();
}

void RangeSlider::setRange(float low, float high)
{
    low = std::clamp(low, 0.0f, 1.0f);
    high = std::clamp(high, 0.0f, 1.0f);
    if (low > high) {
        if (lowThumb->isFocused()) low = high;
        else high = low;
    }
    const bool lowChanged = std::fabs(low - lowProgress) > 0.00001f;
    const bool highChanged = std::fabs(high - highProgress) > 0.00001f;
    lowProgress = low;
    highProgress = high;
    updateUI();
    if (lowChanged) lowEvent.fire(lowProgress);
    // A low-bound subscriber may reconcile and synchronously setRange() the
    // upper bound. That nested call already delivered the corrected high
    // value; do not then emit a stale outer high event again.
    if (highChanged && std::fabs(highProgress - high) < 0.00001f)
        highEvent.fire(highProgress);
}

void RangeSlider::updateUI()
{
    if (!line || !lowThumb || !highThumb) return;
    const float width = getWidth();
    const float height = getHeight();
    const float thumbWidth = lowThumb->getWidth();
    const float paddingWidth = std::max(0.0f, width - thumbWidth);
    const float lowX = paddingWidth * lowProgress;
    const float highX = paddingWidth * highProgress;
    const float trackY = height * 0.5f - line->getHeight() * 0.5f;
    lineEmpty->setDetachedPosition(thumbWidth * 0.5f, trackY);
    lineEmpty->setWidth(std::max(0.0f, width - thumbWidth));
    line->setDetachedPosition(lowX + thumbWidth * 0.5f, trackY);
    line->setWidth(std::max(0.0f, highX - lowX));
    const float thumbY = height * 0.5f - lowThumb->getHeight() * 0.5f;
    lowThumb->setDetachedPosition(lowX, thumbY);
    highThumb->setDetachedPosition(highX, thumbY);
}

void RangeSlider::processThumb(Rectangle* thumb, bool lower)
{
    if (!thumb->isFocused()) return;
    auto& state = Application::getControllerState();
    if (state.buttons[BUTTON_NAV_RIGHT] == state.buttons[BUTTON_NAV_LEFT]) return;
    const float direction = state.buttons[BUTTON_NAV_RIGHT] ? 1.0f : -1.0f;
    const float delta = direction * step / std::max(1.0f, (float)Application::getFPS());
    if (lower) setRange(lowProgress + delta, highProgress);
    else setRange(lowProgress, highProgress + delta);
}

void RangeSlider::draw(NVGcontext* vg, float x, float y, float width, float height,
    Style style, FrameContext* ctx)
{
    processThumb(lowThumb, true);
    processThumb(highThumb, false);
    Box::draw(vg, x, y, width, height, style, ctx);
}

} // namespace brls
