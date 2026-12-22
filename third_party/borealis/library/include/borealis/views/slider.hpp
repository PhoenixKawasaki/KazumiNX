/*
    Copyright 2019-2021 natinusala
    Copyright 2019 p-sam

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

#pragma once

#include <borealis/core/application.hpp>
#include <borealis/core/bind.hpp>
#include <borealis/core/box.hpp>
#include <borealis/views/label.hpp>
#include <borealis/views/rectangle.hpp>

namespace brls
{

class Slider : public Box
{
  public:
    Slider();

    void onLayout() override;
    View* getDefaultFocus() override;
    void draw(NVGcontext* vg, float x, float y, float width, float height, Style style, FrameContext* ctx) override;

    void setProgress(float progress);

    float getProgress();

    Event<float>* getProgressEvent();

    void setStep(float step);

    void setPointerSize(float size);

    static View* create();

  private:
    Rectangle* line;
    Rectangle* lineEmpty;
    Rectangle* pointer;

    Event<float> progressEvent;

    float progress = 1;
    float step = 0.5f;

    void buttonsProcessing();
    void updateUI();
};

// Two thumbs sharing one continuous track. The filled rectangle spans exactly
// from the lower thumb to the upper thumb and therefore visualizes the active
// inclusive filter range. Both thumbs are independently focusable and respond
// to horizontal touch drags and held D-pad left/right.
class RangeSlider : public Box
{
  public:
    RangeSlider();

    void onLayout() override;
    void draw(NVGcontext* vg, float x, float y, float width, float height, Style style, FrameContext* ctx) override;
    View* getDefaultFocus() override { return lowThumb; }

    void setRange(float low, float high);
    void setThumbIds(const std::string& lowId, const std::string& highId)
    {
        lowThumb->setId(lowId);
        highThumb->setId(highId);
    }
    float getLowProgress() const { return lowProgress; }
    float getHighProgress() const { return highProgress; }

    Event<float>* getLowEvent() { return &lowEvent; }
    Event<float>* getHighEvent() { return &highEvent; }

    void setStep(float value) { step = value; }

  private:
    Rectangle* line;
    Rectangle* lineEmpty;
    Rectangle* lowThumb;
    Rectangle* highThumb;
    Event<float> lowEvent;
    Event<float> highEvent;
    float lowProgress = 0.0f;
    float highProgress = 1.0f;
    float step = 0.01f;
    float dragStartProgress = 0.0f;
    void updateUI();
    void processThumb(Rectangle* thumb, bool lower);
};

} // namespace brls
