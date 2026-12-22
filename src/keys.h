// The trainer's hotkeys: one table, each bind changeable on the Game tab's Keys page and kept in
// settings.ini ("key.<name>" = virtual-key code, 0 = no key). Features ask by Id, never by key.
#pragma once

namespace keys {
    enum Id {
        Menu, AllOff, Hotkeys,
        Teleport, Jump, Back, Fly, FlyUp, FlyDown, FlyFast,
        Unflip, Boost, BackToMachine,
        SpeedUp, SpeedDown, SpeedNormal,
        Count
    };
    const char* What(Id id);             // "Teleport to the crosshair"
    const char* Group(Id id);            // heading it is listed under
    int Vk(Id id);                       // 0 when it has no key
    const char* Name(Id id);             // "F2", "Left Alt", "none"
    const char* VkName(int vk);
    // for texts that name a key: Tag is its name, or a mark when it has none; Tidy then takes the part of the text
    // around the mark out again ("Back (F3)" / "Back", "... · F4 switches everything off" / nothing)
    const char* Tag(Id id);
    char* Tidy(char* text);
    const char* Note(Id id);             // its name, "" when it has none (beside a page's heading)
    void QueueMenuPress();
    // does this key press (raw: the message's key, vk: with its side, input::MessageVk) open the menu? Its own key,
    // and Insert too while no other hotkey has Insert, so a menu key that does not reach the game can not lock anyone out
    bool MenuKey(int raw, int vk);
    bool Pressed(Id id);                 // once per press; call once a frame
    bool Down(Id id);                    // held
    void Set(Id id, int vk);             // 0 clears it; a key another bind has is taken from that one (returned by Taken)
    int Default(Id id);
    void Defaults();                     // every bind back to its first key

    // all hotkeys on or off (kept as "keys.on"). Off, only the menu key and the Hotkeys key itself still work;
    // the fly keys too, while flying, as flying is steered with them
    bool On();
    void SetOn(bool on);

    // choosing a new key on the Keys page: while it runs no hotkey fires
    void Capture(Id id);
    int Capturing();                     // the Id being chosen, -1 when none
    void CaptureTick();                  // once a frame
}
