// ORION Media Center - Test fixture: a design with real fonts and no OpenGL.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/concept.hpp"
#include "core/save_file.hpp"
#include "demo/catalog.hpp"
#include "gfx/font.hpp"
#include "ui/fonts.hpp"
#include "font_loader.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace hui::testing
{

// Loads the baked fonts and builds the Context a design needs. Covers are
// not rendered (texture 0): drawing only records shapes, so that is enough to
// exercise every code path of a design.
class ConceptFixture : public ::testing::Test
{
  protected:
    ConceptFixture() : context_{fonts_, catalog_, library_, telemetry_, settings_}
    {
        load("inter-regular", &regular_, &fonts_.regular);
        load("inter-semibold", &semibold_, &fonts_.semibold);
        load("montserrat-medium", &display_, &fonts_.display);
        load("dejavu-sans-mono", &mono_, &fonts_.mono);
        load("press-start-2p", &pixel_, &fonts_.pixel);
        load("patrick-hand", &hand_, &fonts_.hand);
        ui::lend_letters(fonts_, &display_, &hand_);
        // As in the app. They are large and never change: read once.
        static const gfx::Font japanese = load_font("noto-sans-jp");
        static const gfx::Font chinese = load_font("noto-sans-sc");
        for (gfx::Font *face : {&regular_, &semibold_, &display_, &mono_, &pixel_, &hand_})
        {
            face->add_fallback(&japanese, 7);
            face->add_fallback(&chinese, 8);
        }
    }

    static InputFrame idle()
    {
        InputFrame input;
        input.connected = true;
        return input;
    }
    static InputFrame nav(Direction direction)
    {
        InputFrame input = idle();
        input.nav = direction;
        return input;
    }
    static InputFrame press(Action action)
    {
        InputFrame input = idle();
        input.pressed = action_bit(action);
        input.held = input.pressed;
        return input;
    }

    // Sends one input, then lets the design animate for `seconds`.
    void send(app::Concept &design, const InputFrame &input, float seconds = 0.5f)
    {
        feedback_.clear();
        design.update(input, 1.0f / 60.0f, feedback_);
        last_cues_ = feedback_.cues;
        heard_cues_.insert(heard_cues_.end(), feedback_.cues.begin(), feedback_.cues.end());
        for (int frame = 0, frames = static_cast<int>(seconds / (1.0f / 60.0f)); frame < frames;
             ++frame)
        {
            feedback_.clear();
            design.update(idle(), 1.0f / 60.0f, feedback_);
            heard_cues_.insert(heard_cues_.end(), feedback_.cues.begin(), feedback_.cues.end());
        }
    }

    // A cue that answers something another thread brought (a download, a
    // helper) comes frames after any input: listen() before what causes it,
    // and heard() says whether it was played in any frame since.
    void listen()
    {
        heard_cues_.clear();
    }
    bool heard(audio::Cue cue) const
    {
        return times(cue) > 0;
    }
    std::ptrdiff_t times(audio::Cue cue) const
    {
        return std::count_if(heard_cues_.begin(), heard_cues_.end(),
                             [cue](const audio::CueEvent &event) { return event.cue == cue; });
    }

    // True if the last send() asked for this cue.
    bool played(audio::Cue cue) const
    {
        for (const audio::CueEvent &event : last_cues_)
        {
            if (event.cue == cue)
                return true;
        }
        return false;
    }

    // What the design says on screen now: every text it draws, the screen's
    // first and then what lies over it (dialogs, drawers), each as it was
    // drawn. A label cut to fit comes with its dots.
    std::vector<std::string> said(const app::Concept &design)
    {
        frame_.scene.keep_text(true);
        frame_.overlay.keep_text(true);
        frame_.reset();
        design.draw(frame_);
        std::vector<std::string> all = frame_.scene.kept_text();
        all.insert(all.end(), frame_.overlay.kept_text().begin(), frame_.overlay.kept_text().end());
        return all;
    }
    // The same with where each was put on screen: the x it was aligned to
    // and its baseline. The texts of one row of a menu or a form lie on one
    // line (a smaller one a pixel or two higher), which tells a row's label
    // from what is written beside it.
    struct Placed
    {
        std::string text;
        float x = 0.0f;
        float y = 0.0f;
    };
    std::vector<Placed> placed(const app::Concept &design)
    {
        frame_.scene.keep_text(true);
        frame_.overlay.keep_text(true);
        frame_.reset();
        design.draw(frame_);
        std::vector<Placed> all;
        for (const gfx::DrawList *list : {&frame_.scene, &frame_.overlay})
        {
            for (std::size_t i = 0; i < list->kept_text().size(); ++i)
                all.push_back(
                    {list->kept_text()[i], list->kept_text_at()[i].x, list->kept_text_at()[i].y});
        }
        return all;
    }
    // One of those texts is exactly this.
    bool says(const app::Concept &design, const std::string &text)
    {
        for (const std::string &one : said(design))
        {
            if (one == text)
                return true;
        }
        return false;
    }

    // Draws the design and checks every recorded shape is finite.
    void expect_drawable(const app::Concept &design)
    {
        frame_.reset();
        design.draw(frame_);
        for (const gfx::DrawList *list : {&frame_.scene, &frame_.overlay})
        {
            for (const gfx::Instance &instance : list->instances())
            {
                for (float value : instance.rect)
                    ASSERT_TRUE(std::isfinite(value)) << design.info().id;
                for (float value : instance.color_top)
                    ASSERT_TRUE(std::isfinite(value)) << design.info().id;
            }
            for (const gfx::MeshVertex &vertex : list->mesh_vertices())
                ASSERT_TRUE(std::isfinite(vertex.x) && std::isfinite(vertex.y)) << design.info().id;
        }
        EXPECT_FALSE(frame_.scene.empty() && frame_.overlay.empty()) << design.info().id;
    }

    gfx::Font regular_, semibold_, display_, mono_, pixel_, hand_;
    ui::Fonts fonts_;
    demo::Catalog catalog_;
    // Empty unless a test fills it (see library_test.cpp for the fixture folder).
    library::Library library_;
    app::Telemetry telemetry_;
    Settings settings_;
    app::Context context_;
    app::Feedback feedback_;
    std::vector<audio::CueEvent> last_cues_;
    std::vector<audio::CueEvent> heard_cues_; // every frame's, since listen()
    app::Frame frame_;

  private:
    static void load(const char *name, gfx::Font *font, ui::FontRef *ref)
    {
        std::string data;
        const std::string path = std::string(HUI_SOURCE_DIR) + "/assets/fonts/" + name + ".huifont";
        ASSERT_TRUE(save::read_file(path, &data)) << path;
        ASSERT_TRUE(font->load(data)) << font->error();
        ref->font = font;
        ref->texture = 1;
    }
};

} // namespace hui::testing
