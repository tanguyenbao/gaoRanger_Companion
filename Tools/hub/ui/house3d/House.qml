import QtQuick
import QtQuick3D
import QtQuick3D.Helpers

// Smart-home model. Units are centimetres: the house is 600 wide (x) and 400 deep (z); the front (+z) is open for viewing.
// Rooms: LIVING left half, BEDROOM back right, KITCHEN front right. All state comes from the `house` context object.
Item {
    id: root

    component RoomBoard: Rectangle {
        property string title: ""
        property string body: ""
        property color accent: "#9CC4FF"
        width: 640; height: 400
        color: "#14171B"
        border.color: accent
        border.width: 8
        radius: 24
        Column {
            anchors.fill: parent
            anchors.margins: 28
            spacing: 14
            Text { text: title; color: accent; font.pixelSize: 64; font.bold: true }
            Text { text: body; color: "#EEF1F6"; font.pixelSize: 46; lineHeight: 1.1 }
        }
    }

    component Wall: Model {
        source: "#Cube"
        materials: PrincipledMaterial { baseColor: "#C9CED6"; roughness: 0.9 }
    }

    component Lamp: Node {
        property bool lit: false
        property Node roomScope: null
        Model {
            source: "#Sphere"
            scale: Qt.vector3d(0.22, 0.22, 0.22)
            materials: PrincipledMaterial {
                baseColor: lit ? "#FFE9A8" : "#555B66"
                emissiveFactor: lit ? Qt.vector3d(1.0, 0.85, 0.5) : Qt.vector3d(0, 0, 0)
                lighting: PrincipledMaterial.NoLighting
            }
        }
        PointLight {
            scope: roomScope
            brightness: lit ? 4 : 0
            color: "#FFE2A0"
            quadraticFade: 0.0004
            linearFade: 0.002
        }
    }

    View3D {
        id: view
        anchors.fill: parent
        environment: SceneEnvironment {
            clearColor: "#14171B"
            backgroundMode: SceneEnvironment.Color
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: SceneEnvironment.High
        }

        Node { id: originNode; position: Qt.vector3d(0, 40, 0) }

        PerspectiveCamera {
            id: camera
            position: Qt.vector3d(0, 370, 440)
            eulerRotation.x: -38
            clipFar: 4000
        }

        DirectionalLight { eulerRotation.x: -55; eulerRotation.y: -20; brightness: 0.55 }
        DirectionalLight { eulerRotation.x: -40; eulerRotation.y: 110; brightness: 0.3 }

        // base slab (not lit by any room lamp)
        Model {
            source: "#Cube"; scale: Qt.vector3d(6.2, 0.05, 4.2); position: Qt.vector3d(0, -2.5, 0)
            materials: PrincipledMaterial { baseColor: "#3A3F48" }
        }

        // Each room is its own Node with its own walls, so its lamp (Light.scope) lights only that room.
        // The front stays open. Shared walls are doubled thin layers, one per side.

        // ---------- LIVING (left half) ----------
        Node {
            id: livingRoom
            Model {
                source: "#Cube"; scale: Qt.vector3d(2.9, 0.02, 3.9); position: Qt.vector3d(-150, 0.5, 0)
                materials: PrincipledMaterial { baseColor: "#8E7F6A" }
            }
            Wall { scale: Qt.vector3d(3, 1.5, 0.06); position: Qt.vector3d(-150, 75, -200) }
            Wall { scale: Qt.vector3d(0.06, 1.5, 4); position: Qt.vector3d(-300, 75, 0) }
            Wall { scale: Qt.vector3d(0.03, 1.5, 4); position: Qt.vector3d(-1.5, 75, 0) }
            Lamp { position: Qt.vector3d(-150, 135, 160); lit: house.livingLight; roomScope: livingRoom }

            // front door on the left wall: red = locked, green = unlocked and open
            Node {
                position: Qt.vector3d(-298, 0, 90)
                eulerRotation.y: house.doorLocked ? 0 : 75
                Behavior on eulerRotation.y { NumberAnimation { duration: 450 } }
                Model {
                    source: "#Cube"
                    scale: Qt.vector3d(0.05, 0.95, 0.5)
                    position: Qt.vector3d(0, 47, 25)
                    materials: PrincipledMaterial { baseColor: house.doorLocked ? "#C0504D" : "#4FA36A" }
                }
            }

            // ceiling fan
            Node {
                position: Qt.vector3d(-150, 125, 90)
                Model {
                    source: "#Cylinder"; scale: Qt.vector3d(0.12, 0.2, 0.12)
                    materials: PrincipledMaterial { baseColor: "#222" }
                }
                Node {
                    id: blades
                    NumberAnimation on eulerRotation.y {
                        from: 0; to: 360; duration: 700; loops: Animation.Infinite; running: house.fanOn
                    }
                    Repeater3D {
                        model: 3
                        Node {
                            eulerRotation.y: index * 120
                            Model {
                                source: "#Cube"; scale: Qt.vector3d(0.55, 0.02, 0.1); position: Qt.vector3d(30, 0, 0)
                                materials: PrincipledMaterial { baseColor: house.fanOn ? "#9CC4FF" : "#88909C" }
                            }
                        }
                    }
                }
            }

            Model {
                source: "#Rectangle"; scale: Qt.vector3d(2.0, 1.25, 1); position: Qt.vector3d(-150, 80, -195)
                materials: PrincipledMaterial {
                    lighting: PrincipledMaterial.NoLighting; cullMode: Material.NoCulling
                    baseColorMap: Texture { sourceItem: RoomBoard {
                        title: "PHÒNG KHÁCH"; accent: "#E0B97A"
                        body: "Đèn: " + (house.livingLight ? "SÁNG" : "tắt") + "
Quạt: " + (house.fanOn ? "CHẠY" : "tắt")
                              + "
Cửa: " + (house.doorLocked ? "khoá" : "MỞ") + "
Nhiệt độ: " + house.temperatureText
                    } }
                }
            }
        }

        // ---------- BEDROOM (back right) ----------
        Node {
            id: bedroom
            Model {
                source: "#Cube"; scale: Qt.vector3d(2.9, 0.02, 1.9); position: Qt.vector3d(150, 0.5, -100)
                materials: PrincipledMaterial { baseColor: "#6A7F9A" }
            }
            Wall { scale: Qt.vector3d(3, 1.5, 0.06); position: Qt.vector3d(150, 75, -200) }
            Wall { scale: Qt.vector3d(0.06, 1.5, 2); position: Qt.vector3d(300, 75, -100) }
            Wall { scale: Qt.vector3d(0.03, 1.5, 2); position: Qt.vector3d(1.5, 75, -100) }
            Wall { scale: Qt.vector3d(3, 0.5, 0.03); position: Qt.vector3d(150, 25, -1.5) }
            Lamp { position: Qt.vector3d(150, 135, -40); lit: house.bedroomLight; roomScope: bedroom }

            // curtain on the right wall: wide when closed, gathered when open
            Model {
                source: "#Cube"
                position: Qt.vector3d(292, 70, -100)
                scale: Qt.vector3d(0.04, 0.9, house.curtainOpen ? 0.3 : 1.6)
                Behavior on scale { Vector3dAnimation { duration: 500 } }
                materials: PrincipledMaterial { baseColor: "#B66A8E" }
            }

            Model {
                source: "#Rectangle"; scale: Qt.vector3d(2.0, 1.25, 1); position: Qt.vector3d(150, 80, -195)
                materials: PrincipledMaterial {
                    lighting: PrincipledMaterial.NoLighting; cullMode: Material.NoCulling
                    baseColorMap: Texture { sourceItem: RoomBoard {
                        title: "PHÒNG NGỦ"; accent: "#8FB0E0"
                        body: "Đèn: " + (house.bedroomLight ? "SÁNG" : "tắt") + "
Rèm: " + (house.curtainOpen ? "MỞ" : "đóng")
                    } }
                }
            }
        }

        // ---------- KITCHEN (front right) ----------
        Node {
            id: kitchen
            Model {
                source: "#Cube"; scale: Qt.vector3d(2.9, 0.02, 1.9); position: Qt.vector3d(150, 0.5, 100)
                materials: PrincipledMaterial { baseColor: "#7F9A6A" }
            }
            Wall { scale: Qt.vector3d(0.06, 1.5, 2); position: Qt.vector3d(300, 75, 100) }
            Wall { scale: Qt.vector3d(0.03, 1.5, 2); position: Qt.vector3d(1.5, 75, 100) }
            Wall { scale: Qt.vector3d(3, 0.5, 0.03); position: Qt.vector3d(150, 25, 1.5) }
            Lamp { position: Qt.vector3d(150, 135, 140); lit: house.kitchenLight; roomScope: kitchen }

            Model {
                source: "#Rectangle"; scale: Qt.vector3d(1.8, 1.125, 1); position: Qt.vector3d(296, 80, 100); eulerRotation.y: -90
                materials: PrincipledMaterial {
                    lighting: PrincipledMaterial.NoLighting; cullMode: Material.NoCulling
                    baseColorMap: Texture { sourceItem: RoomBoard {
                        title: "BẾP"; accent: "#9CD39C"
                        body: "Đèn: " + (house.kitchenLight ? "SÁNG" : "tắt")
                    } }
                }
            }
        }
    }

    OrbitCameraController {
        anchors.fill: parent
        origin: originNode
        camera: camera
    }

    Text {
        anchors.left: parent.left; anchors.top: parent.top; anchors.margins: 10
        text: house.linkText
        color: "#EEF1F6"; font.pixelSize: 13
    }
    Text {
        anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 8
        text: "kéo chuột: xoay, cuộn: thu phóng"
        color: "#7E8794"; font.pixelSize: 11
    }
}
