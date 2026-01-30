# GUI Tests Documentation - Phase 8

Comprehensive reference for GUI and widget interaction tests in stream-chat-qt.

## Overview

GUI tests verify user interface components and interactions. These tests use Qt's testing framework with offscreen rendering for headless testing.

## Test Files

### 1. Drag-Drop Panes Tests (`test_drag_drop_panes.cpp`)

Tests the split pane drag-and-drop functionality.

**Purpose**: Verify users can reorganize split panes through drag-drop operations.

**Tests**:
- `test_pane_drag_initialization()` - Pane can initiate drag
- `test_drag_enter_acceptance()` - Target accepts drag events
- `test_drop_on_zones()` - Identify drop zones (left/right/center)
- `test_zone_detection()` - Zone percentage calculation
- `test_split_creation_from_drop()` - New splits created on drop

**Example**:
```cpp
// Simulate drag to left zone (0-25% width)
QPoint leftZonePos(target->x() + target->width() * 0.1,
                   target->y() + target->height() / 2);
QDropEvent dropEvent(leftZonePos, Qt::CopyAction, mimeData, ...);
// Should create left split
```

**Zones**:
- **Left Zone (0-25%)**: Create vertical split on left
- **Center Zone (25-75%)**: Create horizontal split (top/bottom)
- **Right Zone (75-100%)**: Create vertical split on right

### 2. Flow Tab Bar Tests (`test_flow_tab_bar_ui.cpp`)

Tests the custom flow-based tab bar widget.

**Purpose**: Verify tab creation, deletion, selection, and reordering.

**Tests**:
- `test_tab_bar_creation()` - Tab bar initialized empty
- `test_tab_insertion()` - Add multiple tabs
- `test_tab_removal()` - Remove individual tabs
- `test_tab_reordering()` - Reorder tabs by drag-drop
- `test_tab_text_display()` - Display channel names
- `test_tab_focus()` - Switch between tabs

**Example**:
```cpp
m_tabWidget->addTab(tab1, "xqc");
m_tabWidget->addTab(tab2, "shroud");
QCOMPARE(m_tabWidget->count(), 2);
m_tabWidget->setCurrentIndex(0);
QCOMPARE(m_tabWidget->currentWidget(), tab1);
```

**Features Tested**:
- Tab count accuracy
- Text display correctness
- Current tab tracking
- Tab addition/removal behavior

### 3. Chat Input Widget Tests (`test_chat_input_widget.cpp`)

Tests the message input field widget.

**Purpose**: Verify text input, multiline support, and focus handling.

**Tests**:
- `test_input_widget_creation()` - Widget initialized
- `test_text_entry()` - Single and multiline text entry
- `test_multiline_input()` - Shift+Enter for new lines
- `test_clear_input()` - Clear button/Ctrl+A delete
- `test_text_selection()` - Select all and partial selection
- `test_placeholder_text()` - Placeholder display and updates
- `test_input_focus()` - Focus management

**Example**:
```cpp
m_inputWidget->setPlainText("Hello world");
QCOMPARE(m_inputWidget->toPlainText(), QString("Hello world"));

m_inputWidget->selectAll();
QString selected = m_inputWidget->textCursor().selectedText();
QCOMPARE(selected, QString("Hello world"));
```

**Features Tested**:
- Text input accuracy
- Multiline support (line breaks)
- Selection and clearing
- Placeholder display
- Focus state

### 4. Channel Sidebar Tests (`test_channel_sidebar_ui.cpp`)

Tests the channel list sidebar widget.

**Purpose**: Verify channel list management, selection, and display.

**Tests**:
- `test_sidebar_creation()` - Sidebar initialized empty
- `test_channel_item_addition()` - Add channels to list
- `test_channel_item_removal()` - Remove channels
- `test_channel_selection()` - Select channels
- `test_channel_display_names()` - Display various name formats
- `test_live_status_display()` - Show live/offline indicators
- `test_channel_ordering()` - Reorder channels

**Example**:
```cpp
m_sidebarWidget->addItem("xqc");
m_sidebarWidget->addItem("shroud");
QCOMPARE(m_sidebarWidget->count(), 2);

m_sidebarWidget->setCurrentRow(0);
QCOMPARE(m_sidebarWidget->item(0)->text(), QString("xqc"));
```

**Live Status Display**:
```cpp
QListWidgetItem* liveItem = new QListWidgetItem("● xqc (LIVE)");
QListWidgetItem* offlineItem = new QListWidgetItem("○ shroud");
```

### 5. Settings UI Tests (`test_settings_ui.cpp`)

Tests the settings dialog and preference controls.

**Purpose**: Verify settings controls work correctly (checkboxes, combos, spinboxes).

**Tests**:
- `test_settings_dialog_creation()` - Dialog initialization
- `test_checkbox_settings()` - Toggle settings
- `test_combobox_settings()` - Select from options
- `test_spinbox_settings()` - Adjust numeric values
- `test_apply_settings()` - Apply changes
- `test_reset_settings()` - Reset to defaults
- `test_theme_selection()` - Select theme (Light/Dark/Auto)

**Example**:
```cpp
QCheckBox* darkMode = new QCheckBox("Enable Dark Mode");
darkMode->setChecked(false);
QVERIFY(!darkMode->isChecked());

darkMode->setChecked(true);
QVERIFY(darkMode->isChecked());
```

**Settings Tested**:
- Dark mode toggle
- Notifications toggle
- Font size (small/medium/large)
- Opacity/transparency level
- Theme selection
- Color preferences

## Running GUI Tests

### All GUI Tests
```bash
cd /path/to/build
ctest -R ui --output-on-failure
```

### Specific GUI Test
```bash
ctest -R "test_drag_drop_panes" --output-on-failure
ctest -R "test_flow_tab_bar_ui" --output-on-failure
ctest -R "test_chat_input_widget" --output-on-failure
ctest -R "test_channel_sidebar_ui" --output-on-failure
ctest -R "test_settings_ui" --output-on-failure
```

### Headless Testing
```bash
QT_QPA_PLATFORM=offscreen ctest -R ui --output-on-failure
```

### With Verbose Output
```bash
ctest -R ui --output-on-failure --verbose
```

## GUI Testing Patterns

### Testing Widget Creation
```cpp
QWidget* widget = new QWidget();
QVERIFY(widget != nullptr);
QVERIFY(widget->isVisible());
```

### Testing User Input
```cpp
QLineEdit* input = new QLineEdit();
input->setText("test");
QCOMPARE(input->text(), QString("test"));
```

### Testing Signal Emission
```cpp
QSignalSpy spy(widget, SIGNAL(clicked()));
widget->click();
QCOMPARE(spy.count(), 1);
```

### Testing Item Lists
```cpp
QListWidget* list = new QListWidget();
list->addItem("Item 1");
list->addItem("Item 2");
QCOMPARE(list->count(), 2);
```

### Testing Tab Widgets
```cpp
QTabWidget* tabs = new QTabWidget();
tabs->addTab(tab1, "Tab 1");
tabs->setCurrentIndex(0);
QCOMPARE(tabs->currentWidget(), tab1);
```

## Common Issues & Solutions

### Issue: "Platform plugin not found"
**Solution**: Use `QT_QPA_PLATFORM=offscreen` environment variable
```bash
QT_QPA_PLATFORM=offscreen ctest -R ui
```

### Issue: "Cannot create window in headless environment"
**Solution**: All GUI tests use offscreen platform. Ensure proper widget initialization:
```cpp
if (!QApplication::instance()) {
    static int argc = 0;
    static char* argv[] = {(char*)"test"};
    m_app = new QApplication(argc, argv);
}
```

### Issue: "Widget not visible"
**Solution**: Call `show()` on widgets and process events:
```cpp
widget->show();
QApplication::processEvents();
```

### Issue: "Text not updated"
**Solution**: Use proper methods for text entry:
```cpp
textEdit->setPlainText("text");  // Direct setting
textEdit->insertPlainText("text");  // Insertion
```

## Performance Considerations

- **Widget Creation**: Minimal overhead in tests
- **Signal Testing**: Use QSignalSpy for async verification
- **Rendering**: Offscreen platform avoids rendering overhead
- **Memory**: Clean up widgets with deleteLater() in tests

## Future GUI Tests

Planned additions:

- [ ] Keyboard shortcut tests
- [ ] Accessibility tests (WCAG compliance)
- [ ] Mouse event tests (right-click menus)
- [ ] Scroll area tests
- [ ] Window state tests (minimize/maximize)
- [ ] Theme switching tests
- [ ] Font scaling tests
- [ ] Color picker tests
- [ ] File dialog tests

## Integration with CI/CD

GUI tests are designed to run in CI/CD pipelines:

```yaml
# GitHub Actions example
- name: Run GUI Tests
  env:
    QT_QPA_PLATFORM: offscreen
  run: |
    cd build
    ctest -R ui --output-on-failure
```

## Best Practices

1. **Use Fixtures**: Create widgets consistently in initTestCase()
2. **Clean Up**: Always delete widgets in cleanupTestCase()
3. **Isolate Tests**: Each test should be independent
4. **Clear Names**: Test names should describe what they verify
5. **Signal Verification**: Use QSignalSpy for async testing
6. **Realistic Data**: Use actual channel/message data in tests
7. **Error Handling**: Test both success and failure paths
8. **Documentation**: Comment complex widget interactions

## Phase 8 Statistics

### Files Created
- test_drag_drop_panes.cpp (170+ lines)
- test_flow_tab_bar_ui.cpp (180+ lines)
- test_chat_input_widget.cpp (200+ lines)
- test_channel_sidebar_ui.cpp (220+ lines)
- test_settings_ui.cpp (200+ lines)

### Tests Implemented
- 5 widget test files
- 35+ GUI test methods
- ~1,000 lines of GUI test code

### Coverage
- Drag-drop functionality
- Tab bar operations
- Text input handling
- List management
- Settings dialogs

## Links

- [Qt Test Framework](https://doc.qt.io/qt-6/qtest.html)
- [Qt Widgets](https://doc.qt.io/qt-6/qtwidgets-index.html)
- [QSignalSpy](https://doc.qt.io/qt-6/qsignalspy.html)
- [QTest Mouse/Keyboard](https://doc.qt.io/qt-6/qtest.html#key-clicks)
