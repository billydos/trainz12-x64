#include "Desktop.h"
#include <jet/KernelStandard.h>

namespace Jet::UI {

InputEvent::Propagation __cdecl Desktop::OnKeyboardEvent(const KeyboardEvent& event)
{
    return context->state && context->state->KeyDown(event) ? InputEvent::STOP : InputEvent::PROPAGATE;
}

InputEvent::Propagation __cdecl Desktop::OnCharEvent(const CharEvent& event)
{
    return event.ch >= 0x20 && context->state && context->state->CharInput(event)
        ? InputEvent::STOP : InputEvent::PROPAGATE;
}

InputEvent::Propagation __cdecl Desktop::OnMouseEvent(const MouseEvent& event)
{
    State* state = context->state;
    if (!state) return InputEvent::PROPAGATE;

    const bool active = state->MouseActive();
    mouse.modifiers = static_cast<unsigned char>(event.header);
    const unsigned button = event.header >> 24;
    switch ((event.header >> 16) & 0xff) {
    case MouseEvent::MOUSE_MOVE:
    case MouseEvent::MOUSE_POSITION:
        if (!(flags & 0x40)) {
            // A new position is latched first; a matching report delivers the accumulated movement.
            if (event.x == mouse.pos.x && event.y == mouse.pos.y) {
                state->Moved(mouse, {mouse.pos.x - previousMouse.pos.x, mouse.pos.y - previousMouse.pos.y});
                previousMouse = mouse;
            } else {
                mouse.pos = {event.x, event.y};
            }
            return context->state->MouseActive() ? InputEvent::STOP : InputEvent::PROPAGATE;
        }
        delta = {event.dx, event.dy};
        state->Delta(mouse, delta);
        if (auto* input = context->input.Get(); input && (flags & 0x80)) {
            const int y = input->GetMouse()->GetAbsY();
            mouse.pos = {input->GetMouse()->GetAbsX(), y};
            previousMouse = mouse;
        }
        break;
    case MouseEvent::MOUSE_DOWN:
        if (button == 0) {
            mouse.buttons |= 1;
            state->LDown(mouse);
        } else if (button == 1) {
            mouse.buttons |= 2;
            state->RDown(mouse);
        }
        break;
    case MouseEvent::MOUSE_UP:
        if (button == 0) {
            mouse.buttons &= ~1;
            state->LUp(mouse);
        } else if (button == 1) {
            mouse.buttons &= ~2;
            state->RUp(mouse);
        }
        break;
    case MouseEvent::MOUSE_CLICK:
        if (button == 0) state->LClick(mouse);
        else if (button == 1) state->RClick(mouse);
        break;
    case MouseEvent::MOUSE_DOUBLE_CLICK:
        if (button == 0) state->DoubleLClick(mouse);
        else if (button == 1) state->DoubleRClick(mouse);
        break;
    case MouseEvent::MOUSE_DRAG_START:
        if (button == 0 && event.buttons && !(event.buttons & (event.buttons - 1)))
            state->LDragBegin({event.x, event.y});
        break;
    case MouseEvent::MOUSE_DRAG_END:
        if (button == 0) state->LDragEnd({event.x, event.y});
        break;
    }

    // Dispatch can switch states. The continuation flag belongs to the new active state.
    if (active && !context->state->GetForceEventContinue()) return InputEvent::STOP;
    context->state->SetForceEventContinue(false);
    return InputEvent::PROPAGATE;
}

void __cdecl Desktop::GetCursorPosition(int& x, int& y)
{
    x = mouse.pos.x;
    y = mouse.pos.y;
}

void __cdecl Desktop::GetCursorPosition(float& x, float& y)
{
    x = static_cast<float>(mouse.pos.x) / context->width;
    y = static_cast<float>(mouse.pos.y) / context->height;
}

void __cdecl Desktop::ResetEvent(Region* region, unsigned delay)
{
    const auto now = Time::Ms();
    if (auto* event = timer.Find(region)) event->deadline = now + delay;
}

} // namespace Jet::UI
