import QtQuick

// Godwit's components/Num.qml. Text with tabular figures, so changing numbers do not jitter sideways.
Label {
    font.features: { "tnum": 1 }
    elide: Text.ElideRight
}
