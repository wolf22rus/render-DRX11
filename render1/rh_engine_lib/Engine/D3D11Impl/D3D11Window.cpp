#include "D3D11Window.h"
#include <DebugUtils/DebugLogger.h>
#include <string>
#include "D3D11Swapchain.h"
#include <Windows.h>

namespace rh::engine
{

D3D11Window::D3D11Window( const D3D11WindowCreateParams &params )
{
    mWndHandle   = params.mWndHandle;
    mDevice      = params.mDevice;
    mDXGIFactory = params.mDXGIFactory;

    SetWindowParamsImpl( params.mWindowParams );
}

D3D11Window::~D3D11Window() { delete mSwapchain; }

bool D3D11Window::SetWindowParams( const WindowParams &params )
{
    return SetWindowParamsImpl( params );
}

SwapchainRequestResult D3D11Window::GetSwapchain()
{
    SwapchainRequestResult res{};
    if ( mIsSwapchainValid && mSwapchain )
    {
        res.mSwapchain = mSwapchain;

        return res;
    }

    if ( mSwapchain )
    {
        delete mSwapchain;
        mSwapchain = nullptr;
    }

    // Setup window params
    RECT rect;
    rect.top    = 0;
    rect.left   = 0;
    rect.right  = static_cast<LONG>( mCurrentParams.mWidth );
    rect.bottom = static_cast<LONG>( mCurrentParams.mHeight );

    // FIX: mWndHandle принадлежит проц��ссу игры (gta_sa.exe). SetWindowPos
    // шлёт WM_WINDOWPOSCHANGING синхронно (SendMessage) в поток игры, а тот
    // в этот момент заблокирован в ExecuteTask(RENDER) и ждёт наш
    // TaskFinishEvent -> гарантированный дедлок. Окно игры НЕ ТРОГАЕМ.
    debug::DebugLogger::Log( "D3D11Window::GetSwapchain: skip SetWindowPos "
                             "(foreign HWND)" );

    // Create new swap-chain
    D3D11SwapchainCreateParams sw_create_params{};
    sw_create_params.mWindowHandle            = mWndHandle;
    sw_create_params.mDXGIFactory             = mDXGIFactory;
    sw_create_params.mDevice                  = mDevice;
    sw_create_params.mPresentParams.mWindowed =
        ( mCurrentParams.mFlags & WindowFlags::FULLSCREEN ) == 0;
    // FIX: BufferCount=2 обязателен для windowed swapchain (1 -> INVALID_CALL)
    sw_create_params.mPresentParams.mBufferCount = 2;
    sw_create_params.mWindowWidth  = mCurrentParams.mWidth;
    sw_create_params.mWindowHeight = mCurrentParams.mHeight;
    sw_create_params.mPresentParams.mUseHDR =
        ( mCurrentParams.mFlags & WindowFlags::HDR_OUTPUT ) == 0;

    res.mSwapchain    = ( mSwapchain = new D3D11Swapchain( sw_create_params ) );
    res.mChanged      = true;
    mIsSwapchainValid = true;

    return res;
}

bool D3D11Window::SetWindowParamsImpl( const WindowParams &params )
{
    mIsSwapchainValid = mCurrentParams.mWidth == params.mWidth &&
                        mCurrentParams.mHeight == params.mHeight;
    mCurrentParams = params;

    rh::debug::DebugLogger::Log(
        "D3D11Window::SetWindowParams " + std::to_string( params.mWidth ) +
        "x" + std::to_string( params.mHeight ) + " flags=" +
        std::to_string( params.mFlags ) + " hwnd=" +
        std::to_string( reinterpret_cast<uint64_t>( mWndHandle ) ) );

    // FIX: окно RenderHook создаётся скрытым — показываем его
    if ( mWndHandle != nullptr )
    {
        // FIX: ShowWindow/UpdateWindow синхронно шлют сообщения в поток игры.
        // Окно игры уже показано самим gta_sa.exe — не мешаем.
        debug::DebugLogger::Log( "D3D11Window: window already owned by "
                                 "game, ShowWindow skipped" );
        rh::debug::DebugLogger::Log( "D3D11Window: ShowWindow called" );
    }

    return true;
}

const WindowParams &D3D11Window::GetWindowParams() { return mCurrentParams; }

}