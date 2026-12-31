#pragma once

namespace Jet::UI {

class Button;
class EditBox;
class Static;
class Switch;

// These four classes have a different complete-object layout in VC8. Never enlarge
// their non-virtual fields: derived controls reuse the tail before ReferenceCount.
Button* NewButton();
EditBox* NewEditBox();
Static* NewStatic();
Switch* NewSwitch();

}  // namespace Jet::UI
