#pragma once
#include "Renderer.h"

class BookMenu
{
public:
    enum class Action
    {
        None,
        Exit,
        Chapter1,
        Chapter2,
        Chapter3,
        Chapter4,
        Chapter5,
        Chapter6,
        Chapter7,
        Chapter8,
        Resume,
        DebugWilderness
    };

    void Reset();

    void OpenChapters();

    Action Update(float dt);
    void Draw(Renderer& renderer, int width, int height, int mouseX, int mouseY) const;
    Action Click(int x, int y, int width, int height);

private:
    enum class Motion
    {
        Still,
        Opening,
        Closing,
        Next,
        Previous
    };

    bool m_Open = false;
    int m_Spread = 0;
    Motion m_Motion = Motion::Still;
    float m_Progress = 0;
    bool m_EnterFirstChapter = false;
    float m_OpenHold = 0;
};
