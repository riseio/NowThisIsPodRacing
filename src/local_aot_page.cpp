#include "local_aot.hpp"
#include "recompui/recompui.h"
#include "elements/ui_button.h"
#include "elements/ui_element.h"
#include "elements/ui_label.h"
#include "elements/ui_container.h"

namespace racer::local_aot {
namespace {
using namespace recompui;
ContextId page_context = ContextId::null();

class Page : public Element {
    Label *title = nullptr, *text = nullptr, *detail = nullptr;
    Element *track = nullptr, *bar = nullptr;
    Button* button = nullptr;
    std::string_view get_type_name() override { return "LocalCompilePage"; }

    void process_event(const Event& event) override {
        if (event.type != EventType::Update) return;
        const Status now = status();
        const bool failed = !now.error.empty();
        track->set_display(failed ? Display::None : Display::Block);
        title->set_text(failed ? "Setup did not finish" : "Getting the game ready");
        text->set_text(failed ? now.error :
            "The game is being compiled from your ROM on this computer. This happens once and takes a minute or two.");
        if (failed) detail->set_text("Nothing was changed. You can start the game again to retry.");
        else if (now.cancelling) detail->set_text("Cancelling...");
        else {
            const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - now.started);
            detail->set_text(now.stage + (now.total ? ": " + std::to_string(now.completed) + " of " + std::to_string(now.total) : "") +
                (now.active ? "  (" + std::to_string(seconds.count()) + " s)" : ""));
        }
        bar->set_width(now.total ? 100.0f * float(now.completed) / float(now.total) : 0.0f, Unit::Percent);
        button->set_text(failed ? "OK" : "Cancel");
        button->set_enabled(!now.cancelling);
        queue_update();
    }
public:
    Page(ResourceId id, Element* parent) : Element(id, parent, Events(EventType::Update), "div", false) {
        ContextId context = get_current_context();
        set_display(Display::Flex);
        set_position(Position::Absolute);
        set_top(0); set_right(0); set_bottom(0); set_left(0);
        set_align_items(AlignItems::Center);
        set_justify_content(JustifyContent::Center);
        set_background_color(theme::color::Background1);
        auto* panel = context.create_element<Container>(this, FlexDirection::Column, JustifyContent::FlexStart);
        panel->set_width(720, Unit::Dp);
        panel->set_height_auto();
        panel->set_gap(20);
        panel->set_padding(28);
        panel->set_border_width(theme::border::width);
        panel->set_border_radius(theme::border::radius_lg);
        panel->set_border_color(theme::color::Border);
        panel->set_background_color(theme::color::ModalOverlay);
        title = context.create_element<Label>(panel, theme::Typography::Header3);
        text = context.create_element<Label>(panel, theme::Typography::Body);
        track = context.create_element<Element>(panel);
        track->set_width(100, Unit::Percent);
        track->set_height(12);
        track->set_border_radius(6);
        track->set_background_color(theme::color::BGShadow);
        bar = context.create_element<Element>(track);
        bar->set_height(12);
        bar->set_width(0, Unit::Percent);
        bar->set_border_radius(6);
        bar->set_background_color(theme::color::Primary);
        detail = context.create_element<Label>(panel, theme::Typography::LabelSM);
        auto* footer = context.create_element<Container>(panel, FlexDirection::Row, JustifyContent::FlexEnd);
        button = context.create_element<Button>(footer, "Cancel", ButtonStyle::Secondary);
        button->add_pressed_callback([] {
            if (status().error.empty()) cancel();
            else {
                dismiss_error();
                hide_context(page_context);
            }
        });
        context.set_autofocus_element(button);
        queue_update();
    }
};
}

void create_page() {
    ContextId previous = try_close_current_context();
    page_context = create_context();
    page_context.open();
    page_context.create_element<Page>(page_context.get_root_element());
    page_context.close();
    if (previous != ContextId::null()) previous.open();
}
void show_page(bool shown) {
    if (page_context == ContextId::null() || is_context_shown(page_context) == shown) return;
    if (shown) show_context(page_context, "");
    else hide_context(page_context);
}
}
