
#ifndef MENU_H
#define MENU_H
struct MenuButton {
    int id;
    const char* label;

    MenuButton(int nId, const char* szLabel) : id(nId), label(szLabel) {}
};
#endif