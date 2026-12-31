// What a folder accepts when something is dragged onto it, open or closed.
#include "folders_internal.h"

namespace {
    std::vector<std::wstring> Paths(IDataObject* data)
    {
        std::vector<std::wstring> paths;
        FORMATETC format = { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        STGMEDIUM medium = {};
        if (FAILED(data->GetData(&format, &medium))) return paths;
        HDROP drop = (HDROP)GlobalLock(medium.hGlobal);
        if (drop)
        {
            UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
            for (UINT i = 0; i < count; i++)
            {
                std::wstring path(DragQueryFileW(drop, i, nullptr, 0), L'\0');
                DragQueryFileW(drop, i, &path[0], (UINT)path.size() + 1);
                paths.push_back(path);
            }
            GlobalUnlock(medium.hGlobal);
        }
        ReleaseStgMedium(&medium);
        return paths;
    }

    class Target : public IDropTarget
    {
    public:
        Target(HWND owner, bool isPopup) : window(owner), popup(isPopup)
        {
            CoCreateInstance(CLSID_DragDropHelper, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&helper));
        }

        HRESULT __stdcall QueryInterface(REFIID id, void** object) override
        {
            if (id == IID_IUnknown || id == IID_IDropTarget) { *object = this; return S_OK; }
            *object = nullptr;
            return E_NOINTERFACE;
        }
        // Lives as long as its window, which lives as long as the program.
        ULONG __stdcall AddRef() override { return 1; }
        ULONG __stdcall Release() override { return 1; }

        HRESULT __stdcall DragEnter(IDataObject* data, DWORD, POINTL at, DWORD* effect) override
        {
            paths = Paths(data);
            fine = popup ? Folders::PopupAccepts(paths) : Folders::Accepts(paths);
            *effect = Allowed(*effect);
            POINT point = { at.x, at.y };
            if (helper) helper->DragEnter(window, data, &point, *effect);
            if (popup && fine) Folders::DragOverPopup(paths, point);
            return S_OK;
        }
        HRESULT __stdcall DragOver(DWORD, POINTL at, DWORD* effect) override
        {
            *effect = Allowed(*effect);
            POINT point = { at.x, at.y };
            if (helper) helper->DragOver(&point, *effect);
            if (popup && fine) Folders::DragOverPopup(paths, point);
            return S_OK;
        }
        HRESULT __stdcall DragLeave() override
        {
            if (helper) helper->DragLeave();
            if (popup) Folders::DragLeftPopup();
            return S_OK;
        }
        HRESULT __stdcall Drop(IDataObject* data, DWORD, POINTL at, DWORD* effect) override
        {
            POINT point = { at.x, at.y };
            if (helper) helper->Drop(data, &point, *effect);
            std::vector<std::wstring> paths = Paths(data);
            if (fine)
            {
                if (popup) Folders::DropOnPopup(paths, point);
                else if (!Folders::OverlayFolder().empty())
                    PostMessageW(Folders::Controller(), Folders::MoveMessage, 0,
                        (LPARAM)new Folders::Move{ Folders::Store(Folders::OverlayFolder()), paths, (size_t)-1 });
            }
            // Kento does the moving, so where it came from must not tidy up after us.
            *effect = DROPEFFECT_NONE;
            return S_OK;
        }

    private:
        DWORD Allowed(DWORD offered) const
        {
            if (!fine) return DROPEFFECT_NONE;
            return offered & DROPEFFECT_MOVE ? DROPEFFECT_MOVE : offered & DROPEFFECT_LINK ? DROPEFFECT_LINK : offered & DROPEFFECT_COPY;
        }

        HWND window;
        bool popup, fine = false;
        std::vector<std::wstring> paths; // what is being dragged over
        IDropTargetHelper* helper = nullptr;
    };
}

IDropTarget* Folders::NewDropTarget(HWND window, bool popup) { return new Target(window, popup); }
