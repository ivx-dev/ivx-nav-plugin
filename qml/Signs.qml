import QtQuick
import Navigation.Items

// The shell's two wishes that a view without a head draws itself: away to the edge, and closed. In the upper corners; where
// those have the shell's own signs, under them. Not over the search, which has a way back of its own.
Item {
    id: signs
    property bool foldable: false
    property bool closable: false
    property bool cornered: false
    signal fold
    signal close
    anchors.fill: parent
    component Sign: Tile {
        id: sign
        property string icon
        signal tapped
        y: signs.cornered ? 66 : 8
        width: 48; height: 48; radius: 24
        Icon { anchors.centerIn: parent; name: sign.icon; color: Theme.tx; size: 22 }
        TapHandler { onTapped: sign.tapped() }
    }
    Sign { objectName: "fold"; visible: signs.foldable; x: 8; icon: "chevron-back"; onTapped: signs.fold() }
    Sign { objectName: "close"; visible: signs.closable; x: signs.width - width - 8; icon: "close"; onTapped: signs.close() }
}
