import Muxxx 1.0 as Muxxx

Muxxx.ControlProxy {

    enum WidgetKind {
        None,
        Searchbar,
        Sidebar,
        LibraryView
    }

    group: "[Library]"
    key: "focused_widget"
}
