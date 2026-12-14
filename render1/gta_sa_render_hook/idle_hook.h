#pragma once
class IdleHook
{
public:
    static void Patch();

private:
    static void Idle( void *data );
    // Тонкая __cdecl-обёртка для RedirectCall из RsEventHandler.
    static void __cdecl IdleTrampoline( void *data );
    /**
     * @brief Updates time counters and deltas
     */
    static void TimeUpdate();
    static void InitPerFrame2D();
    /*!
        Prepares camera params
    */
    static void PrepareRwCamera();
    /*!
        Updates game and audio
    */
    static void GameUpdate();
    /*!
        Renders fronted part of game
    */
    static void RenderHUD();
};
