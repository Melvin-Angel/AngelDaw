#pragma once

#include "../theme/AngelDawLookAndFeel.h"

#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class SplitterBar : public juce::Component {
public:
    explicit SplitterBar(bool horizontal) : horizontal_(horizontal) {
        setMouseCursor(horizontal_ ? juce::MouseCursor::UpDownResizeCursor
                                   : juce::MouseCursor::LeftRightResizeCursor);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(isMouseOverOrDragging() ? Palette::accentTeal.withAlpha(0.55f) : Palette::border);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        lastPos_ = horizontal_ ? e.getScreenY() : e.getScreenX();
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        const int cur = horizontal_ ? e.getScreenY() : e.getScreenX();
        const int delta = cur - lastPos_;
        if (delta != 0) {
            lastPos_ = cur;
            if (onDragged) onDragged(delta);
        }
    }

    std::function<void(int deltaPx)> onDragged;

private:
    bool horizontal_ = true;
    int lastPos_ = 0;
};

} // namespace angeldaw
