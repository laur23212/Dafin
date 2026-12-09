#!/bin/sh
# Builds the harness, links the real QML next to the stand-in controls, and writes the four screenshots
# into docs/screenshots/motion-graphics/. The query.inc is generated from AppController::sceneQuery.
set -e
H=$(cd "$(dirname "$0")" && pwd); R=$(cd "$H/../.." && pwd); C=$R/src/qml/components
for f in $C/motiongraphics/*.qml $C/scenecamera/SceneContext.qml $C/scenecamera/SceneLayersPanel.qml $C/scenecamera/SceneCameraPanel.qml \
         $C/scenecamera/SceneCameraPresets.qml $C/scenecamera/SceneField.qml $C/scenecamera/SceneDepthPanel.qml $C/scenecamera/SceneBlurPanel.qml \
         $C/scenemask/SceneMaskPanel.qml $C/scenefx/SceneMotionPanel.qml $C/scenefx/ScenePickwhip.qml $C/scenefx/ScenePropertyMenu.qml \
         $C/properties/SceneInspector.qml $C/properties/ScenePathsPanel.qml; do ln -sf "$f" "$H/Drift/"; done
(echo "module Drift"; for f in "$H"/Drift/*.qml; do n=$(basename "$f" .qml); case $n in Theme|Workspaces) echo "singleton $n 1.0 $n.qml";; *) echo "$n 1.0 $n.qml";; esac; done) > "$H/Drift/qmldir"
cmake -S "$H" -B "$H/build" -G Ninja >/dev/null && cmake --build "$H/build" >/dev/null
O=$R/docs/screenshots/motion-graphics; mkdir -p "$O"
cd "$H"
./build/mgharness workspace "$O/01-workspace-style.png"
./build/mgharness workspace-camera "$O/02-workspace-camera.png"
./build/mgharness media "$O/03-media-motion-graphics.png"
./build/mgharness clip "$O/04-clip-reduced-inspector.png"
./build/mgharness workspace-graph "$O/05-pro-graph-editor-picture-layer.png"
