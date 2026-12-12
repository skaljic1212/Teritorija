# natID notes (Step 0)

Installed layout on this Mac (arm64) differs from the textbook (`~/Work`, `~/other_bin` no longer exist):

| What | Where |
|---|---|
| SDK (headers, libs, CMake glue) | `~/natID.SDK` (`Common/Include/{gui,td,mu,dp,...}`, `bin/lib`, `DevEnv/*.cmake`) |
| Examples | `~/natID.Examples` (`GUI/`, `A_Selected/`, `LecturesGUI/`, `LecturesAI/`) |
| Build output | `~/natID.RAMDisk/Out/<Solution>/<Config>` (forced by `Common.cmake`) |
| Runtime logs | `~/ba.natID/<app>/Log/*.log` |
| This project | `~/MyWork/Teritorija` (outside natID.*, safe from updates) |

## Tick loop: option (a), `gui::Timer` on the GUI thread

`~/natID.SDK/Common/Include/gui/Timer.h`:
```cpp
Timer(IMessageConsumer* pConsumer, float interval, bool bStart = true); // interval in seconds
void start();  void stop();  void setInterval(float interval);  bool isRunning() const;
void onTimer(const std::function<void()>& fnToCall);
```
Used in `~/natID.Examples/GUI/TestTimer/src/MainView.h` (`_timer(this, 2.0f, false)` + `_timer.onTimer([this]{...})`).
The callback runs on the main thread, so `game.tick()` + `reDraw()` need no mutex. Speed ×2/×4 = run 2/4 ticks per callback
(or `setInterval`). Verified in milestone 1: the canvas counts ticks at 100 ms.

Fallback (not needed): `gui/Thread.h` has `gui::thread::asyncExecInMainThread(fn)` / `syncExecInMainThread(fn)`
to marshal work from a worker thread to the GUI thread.

## CMake (from `~/natID.SDK/DevEnv/Common.cmake`, `GUI/TestTimer/testTimer.cmake`)
- Solution header: `NATID_SDK_ROOT=${HOME}/natID.SDK`, `include(${NATID_SDK_ROOT}/DevEnv/Common.cmake)`, `include(.../natGUI.cmake)`.
- Libs: `MU_LIB_DEBUG/RELEASE`, `NATGUI_LIB_DEBUG/RELEASE`; later `DataProvider.cmake` → `DP_LIB_DEBUG/RELEASE` (SQLite).
- GUI target: `setTargetPropertiesForGUIApp(t plist)`, `setAppIcon(t dir)`, `setIDEPropertiesForGUIExecutable(t dir)` (writes `DevEnv/DevResPaths.txt`), `setPlatformDLLPath(t)`.
- Console target: `setIDEPropertiesForExecutable(t)`.
- Static lib: plain `add_library(... STATIC ...)` (pattern from `LecturesGUI/01_CMakeDemo/02b_EksplicitanExport/myMath/myMath.cmake`).

## App skeleton (`GUI/TestTimer`, `~/MyWork/AILab6`)
- `main.cpp`: `Application app(argc, argv); app.init(app.getProperties()->getValue("translation","BA")); return app.run();` + `<gui/WinMain.h>`.
- `Application : gui::Application` → `gui::Window* createInitialWindow() override { return new MainWindow(); }`.
- `MainWindow : gui::Window`: `gui::Window(gui::Size(w,h))`, `setTitle(tr(..))`, `_menuBar.setAsMain(this)`, `setToolBar(_tb)`, `setCentralView(&view)`.
- `bool onActionItem(gui::ActionItemDescriptor& d)` → `auto [menuID, firstSub, lastSub, actionID] = d.getIDs();`.

## Menu / toolbar (`gui/MenuBar.h`, `gui/ToolBar.h`, `GUI/TestTimer/src/MenuBar.h`, `A_Selected/TestGLAnimation/src/ToolBar.h`)
- `gui::MenuBar(nMenus)`, `gui::SubMenu sub(menuID, tr("x"), nItems)`, `getItems()[i].initAsActionItem(tr, actionID, "n")`, `initAsSeparator()`, `initAsQuitAppActionItem(tr("Quit"),"q")`, `setAsCheckable()`, `_menus[i] = &sub`.
- `gui::ToolBar(const char* id, nAllowed, nDefault)`; `addItem(lbl, gui::Image*, tooltip, menuID, firstSub, lastSub, actionID)`; `addItem(lbl, tooltip, gui::View*)` for an embedded slider.
  **Difference from examples:** `TestGLAnimation` calls `initItem(...)`, which no longer exists in the installed `gui/ToolBar.h`; `addItem` is used instead.
- Slider in toolbar: wrap `gui::Slider` in a `gui::View`, `forwardMessagesTo(window)` on both toolbar and view, handle `bool onChangedValue(gui::Slider*)`.

## Slider (`gui/Slider.h`)
`Slider(const td::String& toolTip, Orientation = Horizontal, bool showValues=false)`, `setRange(min,max,nTicks=-1)`, `setValue(double, bool sendMsg=true)`, `double getValue()`.

## Canvas (`gui/Canvas.h`, `gui/DrawableView.h`, `GUI/TestCanvas`, `GUI/TestScrolledCanvas/src/ViewCanvas.h`)
- Ctor: `gui::Canvas({gui::InputDevice::Event::PrimaryClicks, SecondaryClicks, Zoom, Keyboard, CursorMove, CursorDrag})`.
- `void onDraw(const gui::Rect&) override`; request repaint with `reDraw()` / `reDraw(rect)` (`gui/Frame.h`).
- Input: `onPrimaryButtonPressed/Released`, `onSecondaryButtonPressed`, `onCursorMoved`, `onCursorDragged(const gui::InputDevice&)`, `bool onZoom(...)`, `bool onScroll(...)`, `bool onKeyPressed(const gui::Key&)`, `onResize(const gui::Size&)` (needs `enableResizeEvent(true)`).
- `InputDevice::getModelPoint()` already includes scroll + scale (canvas only). `getScale()` for pinch zoom.
- Scroll/zoom: put canvas in `gui::ViewScroller(Type::ScrollAndAutoHide, Type::ScrollAndAutoHide)` + `setContentView(&canvas)`; canvas overrides `bool getModelSize(gui::Size&) const`; zoom with `scaleToPoint(newScale, modelPoint)`, `getScale()`. `getVisiblePartInModelCoordinates(gui::Rect&)` for culling.
- Keys (`gui/Key.h`): `isVirtual()`, `getVirtual()` (`Key::Virtual::Esc, F1, F2, ...`), `isASCII()`, `getChar()`, `isShiftPressed()`.

## Drawing (`gui/Shape.h`, `gui/DrawableString.h`, `gui/Transformation.h`)
- `gui::Shape`: `createRect / createPolygon(points, n, lw) / createLines / createCircle`; `drawFill(color)`, `drawWire(color[,lw])`, `drawFillAndWire(fill, line)`.
- Static helpers (no prepared Shape needed): `gui::Shape::drawRect(rect, fillColor)`, `drawRect(rect, alpha, fill)`, `drawLine(p1, p2, color, lw, pattern)`.
- `gui::DrawableString s("txt"); s.draw(point|rect, gui::Font::ID::SystemNormal, td::ColorID)`; static `DrawableString::draw(txt, point, font, color)`.
- `gui::Transformation t; t.translate(); t.scale(); t.setToContext()/appendToContext()`; `Transformation::saveContext()/restoreContext()`.

## Colours — important limitation
Shapes only take `td::ColorID` (a fixed named palette in `td/ColorID.h`, ~180 colours: `Beige`, `Navy`, `Crimson`, `DodgerBlue`, ...).
There is no arbitrary RGB fill. Nation colours and "darker border shade" are picked as pairs from this palette
(e.g. `DodgerBlue`/`Navy`, `Crimson`/`DarkRed`). Alpha tint via `Shape::drawRect(r, alpha, color)`.

## Resources
- `res/DevRes.xml` (Langs BA + EN), `res/main.xml` (images from `Common/Icons/*.png`), `res/tr/main_BA.xml`, `res/tr/main_EN.xml`; every `tr()` id in both.

## Database (milestone 6; `dp/IDatabase.h`, `dp/IStatement.h`, `dp/IDataSet.h`)
`IDatabase::createStatement(IStatement::Type, sql)`, `createDataSet(sql, Execution)`; details read in milestone 6.
