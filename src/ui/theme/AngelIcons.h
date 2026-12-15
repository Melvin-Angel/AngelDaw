#pragma once

#include "AngelDawLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class IconButton;

class AngelIcons {
public:
    using IconButton = ::angeldaw::IconButton;
    enum class IconId {
        Mute = 0,
        Solo,
        RecordArm,
        MonitorOff,
        MonitorAuto,
        MonitorIn,
        Metronome,
        CountIn,
        Punch,
        Loop,
        FollowPlayhead,
        Fold,
        Unfold,
        PopOut,
        PopIn,
        Bypass,
        Sidechain,
        Slide,
        ScaleLock,
        Chop,
        Reverse,
        SaveRack,
        Play,
        Stop,
        Record,
        Add,
        Delete,
        Trash,
        Folder,
        Settings,
        Reload,
        Slice
    };

    static juce::Path createPath(IconId id) {
        juce::Path p;
        switch (id) {
            case IconId::Mute: {
                // Speaker + X
                p.startNewSubPath(2.0f, 7.0f);
                p.lineTo(5.0f, 7.0f);
                p.lineTo(9.0f, 3.5f);
                p.lineTo(9.0f, 16.5f);
                p.lineTo(5.0f, 13.0f);
                p.lineTo(2.0f, 13.0f);
                p.closeSubPath();
                p.startNewSubPath(12.0f, 7.0f);
                p.lineTo(17.0f, 13.0f);
                p.startNewSubPath(17.0f, 7.0f);
                p.lineTo(12.0f, 13.0f);
                break;
            }
            case IconId::Solo: {
                // Headphones arch
                p.addArc(4.0f, 4.0f, 12.0f, 11.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
                p.addRoundedRectangle(3.0f, 10.0f, 3.5f, 6.5f, 1.5f);
                p.addRoundedRectangle(13.5f, 10.0f, 3.5f, 6.5f, 1.5f);
                break;
            }
            case IconId::RecordArm:
            case IconId::Record: {
                p.addEllipse(4.5f, 4.5f, 11.0f, 11.0f);
                break;
            }
            case IconId::MonitorOff: {
                p.addEllipse(4.0f, 4.0f, 12.0f, 12.0f);
                p.startNewSubPath(5.5f, 14.5f);
                p.lineTo(14.5f, 5.5f);
                break;
            }
            case IconId::MonitorAuto: {
                // Letter A-like wave/auto monitor
                p.startNewSubPath(4.0f, 15.0f);
                p.lineTo(10.0f, 4.0f);
                p.lineTo(16.0f, 15.0f);
                p.startNewSubPath(6.5f, 11.5f);
                p.lineTo(13.5f, 11.5f);
                break;
            }
            case IconId::MonitorIn: {
                // Arrow entering box
                p.startNewSubPath(2.5f, 10.0f);
                p.lineTo(11.5f, 10.0f);
                p.startNewSubPath(8.5f, 6.5f);
                p.lineTo(12.0f, 10.0f);
                p.lineTo(8.5f, 13.5f);
                p.addRoundedRectangle(12.5f, 4.5f, 5.0f, 11.0f, 1.5f);
                break;
            }
            case IconId::Metronome: {
                p.startNewSubPath(6.0f, 17.0f);
                p.lineTo(8.5f, 3.5f);
                p.lineTo(11.5f, 3.5f);
                p.lineTo(14.0f, 17.0f);
                p.closeSubPath();
                p.startNewSubPath(10.0f, 14.0f);
                p.lineTo(15.5f, 5.5f);
                break;
            }
            case IconId::CountIn: {
                // 4-dot count-in grid / clock
                p.addEllipse(4.0f, 4.0f, 4.0f, 4.0f);
                p.addEllipse(12.0f, 4.0f, 4.0f, 4.0f);
                p.addEllipse(4.0f, 12.0f, 4.0f, 4.0f);
                p.addEllipse(12.0f, 12.0f, 4.0f, 4.0f);
                break;
            }
            case IconId::Punch: {
                // Bracketed punch-in/out marker
                p.startNewSubPath(6.0f, 4.0f);
                p.lineTo(3.5f, 4.0f);
                p.lineTo(3.5f, 16.0f);
                p.lineTo(6.0f, 16.0f);
                p.startNewSubPath(14.0f, 4.0f);
                p.lineTo(16.5f, 4.0f);
                p.lineTo(16.5f, 16.0f);
                p.lineTo(14.0f, 16.0f);
                p.addEllipse(7.5f, 7.5f, 5.0f, 5.0f);
                break;
            }
            case IconId::Loop: {
                p.startNewSubPath(4.0f, 8.0f);
                p.lineTo(15.0f, 8.0f);
                p.startNewSubPath(12.5f, 5.5f);
                p.lineTo(15.5f, 8.0f);
                p.lineTo(12.5f, 10.5f);
                p.startNewSubPath(16.0f, 13.0f);
                p.lineTo(5.0f, 13.0f);
                p.startNewSubPath(7.5f, 10.5f);
                p.lineTo(4.5f, 13.0f);
                p.lineTo(7.5f, 15.5f);
                break;
            }
            case IconId::FollowPlayhead: {
                p.startNewSubPath(10.0f, 3.0f);
                p.lineTo(10.0f, 17.0f);
                p.startNewSubPath(4.0f, 10.0f);
                p.lineTo(7.5f, 10.0f);
                p.startNewSubPath(13.0f, 7.0f);
                p.lineTo(16.5f, 10.0f);
                p.lineTo(13.0f, 13.0f);
                break;
            }
            case IconId::Fold: {
                p.startNewSubPath(5.0f, 7.0f);
                p.lineTo(10.0f, 13.0f);
                p.lineTo(15.0f, 7.0f);
                break;
            }
            case IconId::Unfold: {
                p.startNewSubPath(7.0f, 5.0f);
                p.lineTo(13.0f, 10.0f);
                p.lineTo(7.0f, 15.0f);
                break;
            }
            case IconId::PopOut: {
                p.startNewSubPath(11.0f, 4.0f);
                p.lineTo(16.0f, 4.0f);
                p.lineTo(16.0f, 9.0f);
                p.startNewSubPath(16.0f, 4.0f);
                p.lineTo(9.5f, 10.5f);
                p.startNewSubPath(9.0f, 5.0f);
                p.lineTo(4.5f, 5.0f);
                p.lineTo(4.5f, 15.5f);
                p.lineTo(15.0f, 15.5f);
                p.lineTo(15.0f, 11.0f);
                break;
            }
            case IconId::PopIn: {
                p.startNewSubPath(16.0f, 4.0f);
                p.lineTo(10.5f, 9.5f);
                p.startNewSubPath(10.5f, 5.5f);
                p.lineTo(10.5f, 9.5f);
                p.lineTo(14.5f, 9.5f);
                p.addRoundedRectangle(4.0f, 6.0f, 10.0f, 10.0f, 1.5f);
                break;
            }
            case IconId::Bypass: {
                // Power icon
                p.addArc(4.5f, 5.0f, 11.0f, 11.0f, 0.55f, juce::MathConstants<float>::twoPi - 0.55f, true);
                p.startNewSubPath(10.0f, 3.0f);
                p.lineTo(10.0f, 10.0f);
                break;
            }
            case IconId::Sidechain: {
                // Linked circles / routing
                p.addEllipse(3.5f, 6.0f, 7.5f, 8.0f);
                p.addEllipse(9.0f, 6.0f, 7.5f, 8.0f);
                break;
            }
            case IconId::Slide: {
                // FL-style slide triangle
                p.startNewSubPath(4.0f, 15.0f);
                p.lineTo(16.0f, 15.0f);
                p.lineTo(16.0f, 5.0f);
                p.closeSubPath();
                break;
            }
            case IconId::ScaleLock: {
                // Padlock
                p.addArc(6.5f, 3.5f, 7.0f, 7.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
                p.addRoundedRectangle(5.0f, 8.5f, 10.0f, 8.0f, 1.5f);
                break;
            }
            case IconId::Chop:
            case IconId::Slice: {
                // Vertical blade split
                p.startNewSubPath(10.0f, 2.5f);
                p.lineTo(10.0f, 17.5f);
                p.startNewSubPath(4.0f, 7.0f);
                p.lineTo(7.5f, 10.0f);
                p.lineTo(4.0f, 13.0f);
                p.startNewSubPath(16.0f, 7.0f);
                p.lineTo(12.5f, 10.0f);
                p.lineTo(16.0f, 13.0f);
                break;
            }
            case IconId::Reverse: {
                // Left-pointing double/reverse arrow
                p.startNewSubPath(14.5f, 5.0f);
                p.lineTo(6.5f, 10.0f);
                p.lineTo(14.5f, 15.0f);
                p.closeSubPath();
                p.startNewSubPath(5.0f, 5.0f);
                p.lineTo(5.0f, 15.0f);
                break;
            }
            case IconId::SaveRack: {
                // Save / floppy outline
                p.addRoundedRectangle(4.0f, 4.0f, 12.0f, 12.0f, 1.5f);
                p.addRectangle(6.5f, 4.0f, 6.5f, 4.5f);
                p.addRectangle(6.5f, 11.0f, 7.0f, 5.0f);
                break;
            }
            case IconId::Play: {
                p.startNewSubPath(6.0f, 4.5f);
                p.lineTo(16.0f, 10.0f);
                p.lineTo(6.0f, 15.5f);
                p.closeSubPath();
                break;
            }
            case IconId::Stop: {
                p.addRoundedRectangle(5.0f, 5.0f, 10.0f, 10.0f, 1.5f);
                break;
            }
            case IconId::Add: {
                p.startNewSubPath(10.0f, 4.5f);
                p.lineTo(10.0f, 15.5f);
                p.startNewSubPath(4.5f, 10.0f);
                p.lineTo(15.5f, 10.0f);
                break;
            }
            case IconId::Delete: {
                p.startNewSubPath(5.5f, 5.5f);
                p.lineTo(14.5f, 14.5f);
                p.startNewSubPath(14.5f, 5.5f);
                p.lineTo(5.5f, 14.5f);
                break;
            }
            case IconId::Trash: {
                p.startNewSubPath(4.5f, 6.0f);
                p.lineTo(15.5f, 6.0f);
                p.addRectangle(7.5f, 3.5f, 5.0f, 2.5f);
                p.addRoundedRectangle(5.5f, 6.5f, 9.0f, 10.0f, 1.0f);
                break;
            }
            case IconId::Folder: {
                p.startNewSubPath(3.5f, 5.5f);
                p.lineTo(8.5f, 5.5f);
                p.lineTo(10.0f, 7.5f);
                p.lineTo(16.5f, 7.5f);
                p.lineTo(16.5f, 15.5f);
                p.lineTo(3.5f, 15.5f);
                p.closeSubPath();
                break;
            }
            case IconId::Settings: {
                p.addEllipse(6.5f, 6.5f, 7.0f, 7.0f);
                p.addEllipse(3.5f, 3.5f, 13.0f, 13.0f);
                break;
            }
            case IconId::Reload: {
                p.addArc(4.5f, 4.5f, 11.0f, 11.0f, 0.4f, juce::MathConstants<float>::twoPi - 0.6f, true);
                p.startNewSubPath(13.0f, 3.5f);
                p.lineTo(16.0f, 6.0f);
                p.lineTo(12.5f, 7.5f);
                break;
            }
        }
        return p;
    }

    static bool isFilledIcon(IconId id) noexcept {
        return id == IconId::RecordArm || id == IconId::Record || id == IconId::Play
            || id == IconId::Stop || id == IconId::Slide || id == IconId::CountIn;
    }

    static void drawIcon(juce::Graphics& g,
                         IconId id,
                         juce::Rectangle<float> bounds,
                         juce::Colour colour,
                         float strokeWidth = 1.6f) {
        auto p = createPath(id);
        if (p.isEmpty()) return;
        const auto target = bounds.reduced(std::max(2.0f, bounds.getWidth() * 0.22f),
                                           std::max(2.0f, bounds.getHeight() * 0.22f));
        p.applyTransform(p.getTransformToScaleToFit(target, true));
        g.setColour(colour);
        if (isFilledIcon(id)) {
            g.fillPath(p);
        } else {
            g.strokePath(p, juce::PathStrokeType(strokeWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
};

class IconButton : public juce::Button {
public:
    IconButton(const juce::String& name, AngelIcons::IconId iconId)
        : juce::Button(name), iconId_(iconId) {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setIconId(AngelIcons::IconId id) {
        if (iconId_ != id) {
            iconId_ = id;
            repaint();
        }
    }

    void setBadgeText(const juce::String& badge) {
        if (badgeText_ != badge) {
            badgeText_ = badge;
            repaint();
        }
    }

    std::function<void(const juce::MouseEvent&)> onRightClick;

    void mouseUp(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu() && onRightClick) {
            onRightClick(e);
            return;
        }
        juce::Button::mouseUp(e);
    }

    void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override {
        const bool toggled = getToggleState();
        const auto onCol = findColour(juce::TextButton::buttonOnColourId);
        const auto offCol = findColour(juce::TextButton::buttonColourId);
        auto bg = toggled ? (onCol.isOpaque() ? onCol : Palette::accentAmber)
                          : (offCol.isOpaque() ? offCol : Palette::cardBg);
        if (shouldDrawButtonAsDown) bg = bg.brighter(0.18f);
        else if (shouldDrawButtonAsHighlighted) bg = bg.brighter(0.10f);

        const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(bg);
        g.fillRoundedRectangle(bounds, 4.0f);
        g.setColour(toggled ? bg.brighter(0.25f) : Palette::border);
        g.drawRoundedRectangle(bounds, 4.0f, 1.0f);

        auto iconCol = toggled ? Palette::recessedBg : Palette::textPrimary;
        if (!isEnabled()) iconCol = Palette::textMuted.withAlpha(0.45f);
        if (toggled && bg.getPerceivedBrightness() < 0.45f) iconCol = Palette::textPrimary;

        AngelIcons::drawIcon(g, iconId_, getLocalBounds().toFloat(), iconCol, 1.55f);

        if (badgeText_.isNotEmpty()) {
            g.setColour(iconCol);
            g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
            g.drawText(badgeText_, getLocalBounds().reduced(2, 1), juce::Justification::bottomRight, false);
        }
    }

private:
    AngelIcons::IconId iconId_;
    juce::String badgeText_;
};

} // namespace angeldaw
