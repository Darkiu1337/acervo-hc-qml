import QtQuick
import QtQuick.Layouts
import "../theme"
import "../components"
import "../components/ui"

FocusScope {
    id: readerRoot
    anchors.fill: parent
    visible: Reader.active
    focus: Reader.active
    z: 120

    property bool isFullscreen: false
    signal toggleFullscreenRequested()

    property bool hudVisible: false
    property bool drawerOpen: false
    property bool jumpPromptOpen: false
    property real panX: 0
    property real panY: 0
    property bool isDragging: false
    property string clockText: Qt.formatTime(new Date(), "hh:mm")

    // Zero-blink smooth page-turn transition state
    property int lastSlotIndex: -1
    property string currentShownUrl: ""
    property string currentShownSecondUrl: ""
    property bool currentShownDouble: false
    property string outgoingUrl: ""
    property string outgoingSecondUrl: ""
    property bool outgoingDouble: false
    property real outgoingPanX: 0
    property real outgoingPanY: 0
    property real outgoingScale: 1.0
    property int pendingTurnDir: 1
    property bool awaitingTurnImage: false
    property real inOffsetX: 0
    property real inOpacity: 1.0
    property real outOffsetX: 0
    property real outOpacity: 0.0

    // Reactive active slot directly from ReaderController (updates instantly on image ready / neural upscale ready)
    readonly property var activeSlot: Reader.activeSlot

    // Compute exact rendered image bounds on screen (for accurate pan clamping AND auto-hiding corner status pill)
    readonly property real basePaintedW: {
        if (Reader.isDoubleColumn && activeSlot && activeSlot.secondPageIndex >= 0) {
            return Math.min(readerViewport.width, dblImg1.paintedWidth + dblImg2.paintedWidth + Settings.imageSpace)
        }
        return singleImg.paintedWidth > 0 ? singleImg.paintedWidth : readerViewport.width
    }
    readonly property real basePaintedH: {
        if (Reader.isDoubleColumn && activeSlot && activeSlot.secondPageIndex >= 0) {
            return Math.max(dblImg1.paintedHeight, dblImg2.paintedHeight)
        }
        return singleImg.paintedHeight > 0 ? singleImg.paintedHeight : readerViewport.height
    }

    readonly property bool statusPillOverlapsImage: {
        if (Reader.isVertical || Reader.isHorizontalList) return true
        if (Reader.isFitWidth && Reader.zoomScale <= 1.01) return true
        if (!activeSlot || !activeSlot.imageUrl) return false

        var scaledW = basePaintedW * Reader.zoomScale
        var scaledH = basePaintedH * Reader.zoomScale
        var cx = readerViewport.width / 2.0 + readerRoot.panX
        var cy = readerViewport.height / 2.0 + readerRoot.panY
        var imgRight = cx + scaledW / 2.0
        var imgBottom = cy + scaledH / 2.0
        var imgLeft = cx - scaledW / 2.0
        var imgTop = cy - scaledH / 2.0

        var pillLeft = readerViewport.width - statusPill.width - 18
        var pillTop = readerViewport.height - statusPill.height - 18
        var pillRight = readerViewport.width - 10
        var pillBottom = readerViewport.height - 10

        return (imgRight > pillLeft && imgLeft < pillRight && imgBottom > pillTop && imgTop < pillBottom)
    }

    Timer {
        interval: 15000
        running: Reader.active
        repeat: true
        onTriggered: readerRoot.clockText = Qt.formatTime(new Date(), "hh:mm")
    }

    onVisibleChanged: {
        if (visible) {
            forceActiveFocus()
            clockText = Qt.formatTime(new Date(), "hh:mm")
            hudVisible = false
            drawerOpen = false
            jumpPromptOpen = false
            pageTurnAnim.stop()
            lastSlotIndex = Reader.currentSlot
            currentShownUrl = ""
            currentShownSecondUrl = ""
            currentShownDouble = false
            outgoingUrl = ""
            outgoingSecondUrl = ""
            awaitingTurnImage = false
            inOffsetX = 0
            inOpacity = 1.0
            outOffsetX = 0
            outOpacity = 0.0
            resetPanForNewPage()
        }
    }

    onHudVisibleChanged: {
        if (hudVisible && Settings.showThumbnails && Reader.currentPage >= 0) {
            thumbStrip.positionViewAtIndex(Reader.currentPage, ListView.Center)
        }
    }

    function beginPageTransition(newSlot) {
        if (Reader.isVertical || Reader.isHorizontalList) return
        if (lastSlotIndex >= 0 && lastSlotIndex !== newSlot && currentShownUrl.length > 0) {
            var rawDir = (newSlot > lastSlotIndex) ? 1 : -1
            pendingTurnDir = Reader.isRtl ? -rawDir : rawDir
            pageTurnAnim.stop()
            outgoingUrl = currentShownUrl
            outgoingSecondUrl = currentShownSecondUrl
            outgoingDouble = currentShownDouble
            outgoingPanX = panX
            outgoingPanY = panY
            outgoingScale = Reader.zoomScale
            outOffsetX = 0
            outOpacity = 1.0
            awaitingTurnImage = true
            // Hold incoming invisible until decoded (prevents black blink) unless already empty/loading
            var nextUrl = activeSlot && activeSlot.imageUrl ? activeSlot.imageUrl : ""
            if (nextUrl.length === 0) {
                // Page not cached yet: fade out outgoing cleanly so loading indicator is visible
                outgoingUrl = ""
                outOpacity = 0.0
                inOffsetX = 0
                inOpacity = 1.0
                awaitingTurnImage = false
            } else {
                inOpacity = 0.0
                inOffsetX = 0
            }
        }
        lastSlotIndex = newSlot
    }

    function commitIncomingReady() {
        var url1 = activeSlot && activeSlot.imageUrl ? activeSlot.imageUrl : ""
        var url2 = activeSlot && activeSlot.secondImageUrl ? activeSlot.secondImageUrl : ""
        var isDbl = Reader.isDoubleColumn && activeSlot && activeSlot.secondPageIndex !== undefined && activeSlot.secondPageIndex >= 0

        if (awaitingTurnImage) {
            awaitingTurnImage = false
            var mode = Settings.pageTurnTransition
            if (mode === "none" || outgoingUrl.length === 0) {
                outgoingUrl = ""
                outOpacity = 0.0
                outOffsetX = 0
                inOffsetX = 0
                inOpacity = 1.0
            } else {
                var slideDist = (mode === "slide") ? zoomCanvas.width : (mode === "slideFade" ? Math.min(110, zoomCanvas.width * 0.08) : 0)
                animInX.from = pendingTurnDir * slideDist
                animInX.to = 0
                animOutX.from = 0
                animOutX.to = -pendingTurnDir * slideDist
                animInOp.from = (mode === "slide") ? 1.0 : 0.0
                animInOp.to = 1.0
                animOutOp.from = 1.0
                animOutOp.to = (mode === "slide") ? 1.0 : 0.0
                inOffsetX = animInX.from
                inOpacity = animInOp.from
                outOffsetX = 0
                outOpacity = 1.0
                pageTurnAnim.restart()
            }
        } else {
            // Same-page upgrade (e.g. neural upscale finished): seamless swap with zero blink
            outgoingUrl = ""
            outOpacity = 0.0
            inOffsetX = 0
            inOpacity = 1.0
        }

        if (url1.length > 0) {
            currentShownUrl = url1
            currentShownSecondUrl = url2
            currentShownDouble = isDbl
        }
    }

    ParallelAnimation {
        id: pageTurnAnim
        NumberAnimation { id: animInX; target: readerRoot; property: "inOffsetX"; duration: Settings.pageTurnDurationMs; easing.type: Easing.OutCubic }
        NumberAnimation { id: animOutX; target: readerRoot; property: "outOffsetX"; duration: Settings.pageTurnDurationMs; easing.type: Easing.OutCubic }
        NumberAnimation { id: animInOp; target: readerRoot; property: "inOpacity"; duration: Settings.pageTurnDurationMs; easing.type: Easing.OutCubic }
        NumberAnimation { id: animOutOp; target: readerRoot; property: "outOpacity"; duration: Settings.pageTurnDurationMs; easing.type: Easing.OutCubic }
        onStopped: {
            readerRoot.outgoingUrl = ""
            readerRoot.outOpacity = 0.0
            readerRoot.outOffsetX = 0
            readerRoot.inOffsetX = 0
            readerRoot.inOpacity = 1.0
        }
    }

    Connections {
        target: Reader
        function onCurrentPageChanged() {
            beginPageTransition(Reader.currentSlot)
            resetPanForNewPage()
            fitWidthFlick.contentY = 0
            if (Reader.isVertical && verticalList.currentIndex !== Reader.currentSlot) {
                verticalList.positionViewAtIndex(Reader.currentSlot, ListView.Beginning)
            } else if (Reader.isHorizontalList && horizList.currentIndex !== Reader.currentSlot) {
                horizList.positionViewAtIndex(Reader.currentSlot, ListView.Beginning)
            }
            if (readerRoot.hudVisible && Settings.showThumbnails) {
                thumbStrip.positionViewAtIndex(Reader.currentPage, ListView.Contain)
            }
        }
    }

    function resetPanForNewPage() {
        panX = 0
        if (Settings.alignToTopWhenTurnPage && Reader.zoomScale > 1.01) {
            var maxY = Math.max(0, (basePaintedH * Reader.zoomScale - readerViewport.height) / 2.0)
            panY = maxY
        } else {
            panY = 0
        }
    }

    function clampPan() {
        var maxX = Math.max(0, (basePaintedW * Reader.zoomScale - readerViewport.width) / 2.0)
        var maxY = Math.max(0, (basePaintedH * Reader.zoomScale - readerViewport.height) / 2.0)
        panX = Math.max(-maxX, Math.min(maxX, panX))
        panY = Math.max(-maxY, Math.min(maxY, panY))
    }

    function zoomAtPoint(deltaFactor, mouseX, mouseY) {
        var oldScale = Reader.zoomScale
        var newScale = Math.max(1.0, Math.min(4.0, oldScale * deltaFactor))
        if (Math.abs(newScale - oldScale) < 0.001) return
        var cx = readerViewport.width / 2.0
        var cy = readerViewport.height / 2.0
        var relX = mouseX - cx
        var relY = mouseY - cy
        var ratio = newScale / oldScale
        panX = relX - (relX - panX) * ratio
        panY = relY - (relY - panY) * ratio
        Reader.zoomScale = newScale
        if (newScale <= 1.001) { panX = 0; panY = 0 }
        else clampPan()
    }

    function turnLeft() {
        if (Reader.isRtl) Reader.nextSlot()
        else Reader.prevSlot()
    }

    function turnRight() {
        if (Reader.isRtl) Reader.prevSlot()
        else Reader.nextSlot()
    }

    Keys.onPressed: function(event) {
        if (Security.locked || Security.blurred) return
        if (jumpPromptOpen) {
            if (event.key === Qt.Key_Escape) { jumpPromptOpen = false; event.accepted = true }
            return
        }
        var ctrlOrAlt = (event.modifiers & (Qt.ControlModifier | Qt.AltModifier)) !== 0
        var zoomed = Reader.zoomScale > 1.01
        var arrowPan = Settings.arrowPanWhenZoomed
        var stepFrac = Math.max(4, Math.min(40, Settings.arrowPanStepPercent)) / 100.0
        var panStepX = Math.max(24, Math.round(readerViewport.width * stepFrac))
        var panStepY = Math.max(24, Math.round(readerViewport.height * stepFrac))

        if (event.key === Qt.Key_Escape) {
            if (drawerOpen) drawerOpen = false
            else if (hudVisible) hudVisible = false
            else Reader.close()
            event.accepted = true
        } else if (event.key === Qt.Key_F11) {
            readerRoot.toggleFullscreenRequested()
            event.accepted = true
        } else if (event.key === Qt.Key_Space) {
            hudVisible = !hudVisible
            event.accepted = true
        } else if (event.key === Qt.Key_PageDown) {
            Reader.nextSlot(); event.accepted = true
        } else if (event.key === Qt.Key_PageUp) {
            Reader.prevSlot(); event.accepted = true
        } else if (event.key === Qt.Key_Left) {
            if (ctrlOrAlt || !zoomed || !arrowPan) {
                turnLeft()
            } else {
                panX += panStepX
                clampPan()
            }
            event.accepted = true
        } else if (event.key === Qt.Key_Right) {
            if (ctrlOrAlt || !zoomed || !arrowPan) {
                turnRight()
            } else {
                panX -= panStepX
                clampPan()
            }
            event.accepted = true
        } else if (event.key === Qt.Key_Up) {
            if (Reader.isVertical) verticalList.contentY = Math.max(0, verticalList.contentY - 140)
            else if (zoomed && arrowPan) { panY += panStepY; clampPan() }
            event.accepted = true
        } else if (event.key === Qt.Key_Down) {
            if (Reader.isVertical) verticalList.contentY = Math.min(Math.max(0, verticalList.contentHeight - verticalList.height), verticalList.contentY + 140)
            else if (zoomed && arrowPan) { panY -= panStepY; clampPan() }
            event.accepted = true
        } else if (event.key === Qt.Key_Plus || event.key === Qt.Key_Equal) {
            Reader.zoomIn(); clampPan(); event.accepted = true
        } else if (event.key === Qt.Key_Minus) {
            Reader.zoomOut(); clampPan(); event.accepted = true
        } else if (event.key === Qt.Key_0) {
            Reader.resetZoom(); panX = 0; panY = 0; event.accepted = true
        } else if (event.key === Qt.Key_M) {
            Reader.toggleFirstPageAlone(); event.accepted = true
        } else if (event.key === Qt.Key_U) {
            Reader.toggleGalleryNeuralUpscale(); event.accepted = true
        } else if (event.key === Qt.Key_G) {
            jumpPromptOpen = true; jumpInput.text = String(Reader.currentPage + 1); jumpInput.forceInputFocus(); jumpInput.selectAll(); event.accepted = true
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgDeep
    }

    Item {
        id: readerViewport
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: settingsDrawer.left
        clip: true
        onWidthChanged: if (Reader.active && Reader.zoomScale > 1.0) readerRoot.clampPan()
        onHeightChanged: if (Reader.active && Reader.zoomScale > 1.0) readerRoot.clampPan()

    // MODE 1 & 2: SINGLE PAGE / FIT-WIDTH / DOUBLE COLUMN
    Item {
        id: pagedStage
        anchors.fill: parent
        visible: !Reader.isVertical && !Reader.isHorizontalList
        clip: true

        Flickable {
            id: fitWidthFlick
            anchors.fill: parent
            visible: Reader.isFitWidth && Reader.zoomScale <= 1.01
            contentWidth: width
            contentHeight: Math.max(height, fitWidthImg.implicitHeight > 0 && fitWidthImg.implicitWidth > 0
                                            ? width * (fitWidthImg.implicitHeight / fitWidthImg.implicitWidth)
                                            : height)
            clip: true

            Image {
                id: fitWidthImg
                width: fitWidthFlick.width
                height: implicitHeight > 0 && implicitWidth > 0 ? width * (implicitHeight / implicitWidth) : fitWidthFlick.height
                source: (pagedStage.visible && fitWidthFlick.visible && readerRoot.activeSlot && readerRoot.activeSlot.imageUrl)
                        ? readerRoot.activeSlot.imageUrl : ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true; smooth: true; mipmap: true; cache: false
            }
        }

        Item {
            id: zoomCanvas
            anchors.fill: parent
            visible: !(Reader.isFitWidth && Reader.zoomScale <= 1.01)

            // Outgoing previous page layer (holds last frame steady while decoding & animates out smoothly)
            Item {
                id: outgoingLayer
                visible: readerRoot.outgoingUrl.length > 0 && readerRoot.outOpacity > 0.005
                width: zoomCanvas.width
                height: zoomCanvas.height
                x: readerRoot.outgoingPanX + readerRoot.outOffsetX
                y: readerRoot.outgoingPanY
                scale: readerRoot.outgoingScale
                opacity: readerRoot.outOpacity

                Image {
                    visible: !readerRoot.outgoingDouble
                    anchors.fill: parent
                    source: readerRoot.outgoingUrl
                    fillMode: Image.PreserveAspectFit
                    asynchronous: false; smooth: true; mipmap: true; cache: true
                }

                Row {
                    visible: readerRoot.outgoingDouble
                    anchors.fill: parent
                    layoutDirection: Reader.isRtl ? Qt.RightToLeft : Qt.LeftToRight
                    spacing: Settings.imageSpace

                    Image {
                        width: (parent.width - parent.spacing) / 2
                        height: parent.height
                        source: readerRoot.outgoingUrl
                        fillMode: Image.PreserveAspectFit
                        horizontalAlignment: Reader.isRtl ? Image.AlignLeft : Image.AlignRight
                        asynchronous: false; smooth: true; mipmap: true; cache: true
                    }
                    Image {
                        width: (parent.width - parent.spacing) / 2
                        height: parent.height
                        source: readerRoot.outgoingSecondUrl
                        fillMode: Image.PreserveAspectFit
                        horizontalAlignment: Reader.isRtl ? Image.AlignRight : Image.AlignLeft
                        asynchronous: false; smooth: true; mipmap: true; cache: true
                    }
                }
            }

            // NO anchors.centerIn here! Positioning via x/y allows arrow-key & drag panning + smooth page slide.
            Item {
                id: transformLayer
                width: zoomCanvas.width
                height: zoomCanvas.height
                scale: Reader.zoomScale
                x: readerRoot.panX + readerRoot.inOffsetX
                y: readerRoot.panY
                opacity: readerRoot.inOpacity

                Behavior on scale {
                    enabled: !readerRoot.isDragging && !pageTurnAnim.running
                    NumberAnimation { duration: 110; easing.type: Easing.OutCubic }
                }
                Behavior on x {
                    enabled: !readerRoot.isDragging && !pageTurnAnim.running && !readerRoot.awaitingTurnImage
                    NumberAnimation { duration: 100; easing.type: Easing.OutCubic }
                }
                Behavior on y {
                    enabled: !readerRoot.isDragging && !pageTurnAnim.running && !readerRoot.awaitingTurnImage
                    NumberAnimation { duration: 100; easing.type: Easing.OutCubic }
                }

                Image {
                    id: singleImg
                    visible: !Reader.isDoubleColumn || !readerRoot.activeSlot || (readerRoot.activeSlot.secondPageIndex === undefined || readerRoot.activeSlot.secondPageIndex < 0)
                    anchors.fill: parent
                    source: (pagedStage.visible && zoomCanvas.visible && visible && readerRoot.activeSlot && readerRoot.activeSlot.imageUrl)
                            ? readerRoot.activeSlot.imageUrl : ""
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true; smooth: true; mipmap: true; cache: true
                    onStatusChanged: {
                        if (visible && status === Image.Ready) {
                            readerRoot.commitIncomingReady()
                        } else if (visible && status === Image.Error && readerRoot.awaitingTurnImage) {
                            readerRoot.awaitingTurnImage = false
                            readerRoot.outgoingUrl = ""
                            readerRoot.outOpacity = 0.0
                            readerRoot.inOpacity = 1.0
                        }
                    }
                    onSourceChanged: {
                        if (visible && status === Image.Ready && source.toString().length > 0) {
                            readerRoot.commitIncomingReady()
                        }
                    }
                }

                Row {
                    id: dblRow
                    visible: Reader.isDoubleColumn && readerRoot.activeSlot && readerRoot.activeSlot.secondPageIndex !== undefined && readerRoot.activeSlot.secondPageIndex >= 0
                    anchors.fill: parent
                    layoutDirection: Reader.isRtl ? Qt.RightToLeft : Qt.LeftToRight
                    spacing: Settings.imageSpace

                    function checkDoubleReady() {
                        if (!visible) return
                        var ok1 = (dblImg1.status === Image.Ready && dblImg1.source.toString().length > 0)
                        var ok2 = (dblImg2.source.toString().length === 0 || dblImg2.status === Image.Ready || dblImg2.status === Image.Error)
                        if (ok1 && ok2) {
                            readerRoot.commitIncomingReady()
                        } else if (dblImg1.status === Image.Error && readerRoot.awaitingTurnImage) {
                            readerRoot.awaitingTurnImage = false
                            readerRoot.outgoingUrl = ""
                            readerRoot.outOpacity = 0.0
                            readerRoot.inOpacity = 1.0
                        }
                    }

                    Image {
                        id: dblImg1
                        width: (parent.width - parent.spacing) / 2
                        height: parent.height
                        source: (pagedStage.visible && zoomCanvas.visible && dblRow.visible && readerRoot.activeSlot && readerRoot.activeSlot.imageUrl)
                                ? readerRoot.activeSlot.imageUrl : ""
                        fillMode: Image.PreserveAspectFit
                        horizontalAlignment: Reader.isRtl ? Image.AlignLeft : Image.AlignRight
                        asynchronous: true; smooth: true; mipmap: true; cache: true
                        onStatusChanged: dblRow.checkDoubleReady()
                        onSourceChanged: dblRow.checkDoubleReady()
                    }
                    Image {
                        id: dblImg2
                        width: (parent.width - parent.spacing) / 2
                        height: parent.height
                        source: (pagedStage.visible && zoomCanvas.visible && dblRow.visible && readerRoot.activeSlot && readerRoot.activeSlot.secondImageUrl)
                                ? readerRoot.activeSlot.secondImageUrl : ""
                        fillMode: Image.PreserveAspectFit
                        horizontalAlignment: Reader.isRtl ? Image.AlignRight : Image.AlignLeft
                        asynchronous: true; smooth: true; mipmap: true; cache: true
                        onStatusChanged: dblRow.checkDoubleReady()
                        onSourceChanged: dblRow.checkDoubleReady()
                    }
                }
            }
        }

        // Loading / Error placeholder — disappears the instant activeSlot.status becomes "ready" AND image finishes decoding
        Column {
            anchors.centerIn: parent
            spacing: 12
            readonly property bool imgLoading: singleImg.visible && singleImg.status === Image.Loading
            readonly property bool slotWaiting: !readerRoot.activeSlot || readerRoot.activeSlot.status === "loading" || readerRoot.activeSlot.status === "error" || !readerRoot.activeSlot.imageUrl
            visible: !readerRoot.awaitingTurnImage && (slotWaiting || (imgLoading && singleImg.paintedWidth <= 0 && readerRoot.outgoingUrl.length === 0))

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: readerRoot.activeSlot && readerRoot.activeSlot.status === "error"
                      ? (readerRoot.activeSlot.errorMessage || "Erro ao carregar página")
                      : ("Carregando página " + (Reader.currentPage + 1) + "...")
                color: readerRoot.activeSlot && readerRoot.activeSlot.status === "error" ? Theme.red : Theme.fgMuted
                font.family: Theme.fontMono
                font.pixelSize: 13
            }

            AppButton {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: readerRoot.activeSlot && readerRoot.activeSlot.status === "error"
                variant: "accent-subtle"
                iconName: "refresh"
                text: Theme.tr("reader.reloadPage")
                onClicked: Reader.reloadPage(Reader.currentPage)
            }
        }

        MouseArea {
            id: stageMa
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.BackButton | Qt.ForwardButton
            hoverEnabled: true

            property real dragStartX: 0
            property real dragStartY: 0
            property real origPanX: 0
            property real origPanY: 0
            property bool dragged: false

            onPressed: function(mouse) {
                readerRoot.forceActiveFocus()
                dragged = false
                if (mouse.button === Qt.LeftButton) {
                    dragStartX = mouse.x; dragStartY = mouse.y
                    origPanX = readerRoot.panX; origPanY = readerRoot.panY
                }
            }

            onPositionChanged: function(mouse) {
                if ((mouse.buttons & Qt.LeftButton) && Reader.zoomScale > 1.01) {
                    var dx = mouse.x - dragStartX
                    var dy = mouse.y - dragStartY
                    if (Math.abs(dx) > 4 || Math.abs(dy) > 4) {
                        dragged = true
                        readerRoot.isDragging = true
                    }
                    readerRoot.panX = origPanX + dx
                    readerRoot.panY = origPanY + dy
                    readerRoot.clampPan()
                }
            }

            onReleased: {
                readerRoot.isDragging = false
            }

            onDoubleClicked: function(mouse) {
                if (mouse.button === Qt.LeftButton) {
                    if (Reader.zoomScale > 1.05) {
                        Reader.resetZoom(); readerRoot.panX = 0; readerRoot.panY = 0
                    } else {
                        readerRoot.zoomAtPoint(1.8, mouse.x, mouse.y)
                    }
                }
            }

            onClicked: function(mouse) {
                if (dragged) return
                if (mouse.button === Qt.RightButton) { openPageContextMenu(mouse.x, mouse.y); return }
                if (mouse.button === Qt.BackButton) { Reader.prevSlot(); return }
                if (mouse.button === Qt.ForwardButton) { Reader.nextSlot(); return }

                var rx = mouse.x / width
                var ry = mouse.y / height
                if (Settings.tapZonePreset === "vertical") {
                    if (ry < 0.30) Reader.prevSlot()
                    else if (ry > 0.70) Reader.nextSlot()
                    else readerRoot.hudVisible = !readerRoot.hudVisible
                } else {
                    if (rx < 0.30) readerRoot.turnLeft()
                    else if (rx > 0.70) readerRoot.turnRight()
                    else readerRoot.hudVisible = !readerRoot.hudVisible
                }
            }

            onWheel: function(wheel) {
                if (wheel.modifiers & Qt.ControlModifier) {
                    var step = Settings.zoomStepPercent / 100.0
                    var factor = wheel.angleDelta.y > 0 ? (1.0 + step) : (1.0 / (1.0 + step))
                    readerRoot.zoomAtPoint(factor, wheel.x, wheel.y)
                    wheel.accepted = true
                    return
                }
                if (Reader.isFitWidth && Reader.zoomScale <= 1.01) {
                    var ny = fitWidthFlick.contentY - wheel.angleDelta.y * Settings.wheelScrollSpeed * 0.85
                    fitWidthFlick.contentY = Math.max(0, Math.min(Math.max(0, fitWidthFlick.contentHeight - fitWidthFlick.height), ny))
                    wheel.accepted = true
                    return
                }
                if (Reader.zoomScale > 1.01) {
                    readerRoot.panY += wheel.angleDelta.y * Settings.wheelScrollSpeed * 0.55
                    readerRoot.clampPan()
                    wheel.accepted = true
                    return
                }
                if (wheel.angleDelta.y < 0) Reader.nextSlot()
                else if (wheel.angleDelta.y > 0) Reader.prevSlot()
                wheel.accepted = true
            }
        }
    }

    // MODE 3: VERTICAL WEBTOON SCROLL
    ListView {
        id: verticalList
        anchors.fill: parent
        visible: Reader.isVertical
        model: Reader.isVertical ? Reader.pageModel : null
        spacing: Settings.imageSpace
        cacheBuffer: 1200
        boundsBehavior: Flickable.StopAtBounds
        pixelAligned: true
        clip: true

        delegate: Item {
            width: verticalList.width
            readonly property real targetW: width * (Settings.imageRegionWidthRatio / 100.0)
            readonly property real aspectH: (model.imgWidth > 0 && model.imgHeight > 0)
                                            ? targetW * (model.imgHeight / model.imgWidth)
                                            : verticalList.height * 0.92
            height: Math.max(220, aspectH)

            Image {
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.targetW; height: parent.height
                source: model.imageUrl
                fillMode: Image.PreserveAspectFit
                asynchronous: true; smooth: true; mipmap: true; cache: false
            }

            Text {
                visible: model.status !== "ready"
                anchors.centerIn: parent
                text: model.status === "error" ? (model.errorMessage || "Erro") : ("Página " + (model.pageIndex + 1) + "...")
                color: model.status === "error" ? Theme.red : Theme.fgMuted
                font.family: Theme.fontMono; font.pixelSize: 12
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: function(m) {
                    if (m.button === Qt.RightButton) {
                        var p = mapToItem(readerRoot, m.x, m.y)
                        openPageContextMenu(p.x, p.y)
                    } else readerRoot.hudVisible = !readerRoot.hudVisible
                }
            }
        }

        onMovementEnded: syncVerticalCurrent()
        onContentYChanged: vertSyncDebounce.restart()
        Timer { id: vertSyncDebounce; interval: 180; onTriggered: verticalList.syncVerticalCurrent() }
        function syncVerticalCurrent() {
            var idx = indexAt(width / 2, contentY + height * 0.35)
            if (idx >= 0 && idx !== Reader.currentSlot) Reader.goToSlot(idx)
        }
    }

    // MODE 4: HORIZONTAL CONTINUOUS STRIP
    ListView {
        id: horizList
        anchors.fill: parent
        visible: Reader.isHorizontalList
        orientation: ListView.Horizontal
        layoutDirection: Reader.isRtl ? Qt.RightToLeft : Qt.LeftToRight
        model: Reader.isHorizontalList ? Reader.pageModel : null
        spacing: Settings.imageSpace
        cacheBuffer: 1000
        boundsBehavior: Flickable.StopAtBounds
        pixelAligned: true
        clip: true

        delegate: Item {
            height: horizList.height
            width: (model.imgWidth > 0 && model.imgHeight > 0)
                   ? Math.max(260, height * (model.imgWidth / model.imgHeight))
                   : horizList.width * 0.72

            Image {
                anchors.fill: parent
                source: model.imageUrl
                fillMode: Image.PreserveAspectFit
                asynchronous: true; smooth: true; mipmap: true; cache: false
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: function(m) {
                    if (m.button === Qt.RightButton) {
                        var p = mapToItem(readerRoot, m.x, m.y)
                        openPageContextMenu(p.x, p.y)
                    } else readerRoot.hudVisible = !readerRoot.hudVisible
                }
                onWheel: function(w) {
                    var delta = w.angleDelta.y * Settings.wheelScrollSpeed * 1.1
                    var minX = horizList.originX
                    var maxX = horizList.originX + Math.max(0, horizList.contentWidth - horizList.width)
                    var dir = Reader.isRtl ? 1 : -1
                    horizList.contentX = Math.max(minX, Math.min(maxX, horizList.contentX + dir * delta))
                    w.accepted = true
                }
            }
        }

        onMovementEnded: syncHorizontalCurrent()
        onContentXChanged: horizSyncDebounce.restart()
        Timer { id: horizSyncDebounce; interval: 180; onTriggered: horizList.syncHorizontalCurrent() }
        function syncHorizontalCurrent() {
            var idx = indexAt(contentX + width * 0.5, height / 2)
            if (idx >= 0 && idx !== Reader.currentSlot) Reader.goToSlot(idx)
        }
    }

    // Corner Status Pill — automatically fades out whenever the rendered image covers this corner!
    Rectangle {
        id: statusPill
        readonly property bool shouldShow: Settings.showStatusInfo && !readerRoot.hudVisible && !readerRoot.statusPillOverlapsImage
        opacity: shouldShow ? 1.0 : 0.0
        visible: opacity > 0.01
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 14
        height: 26
        width: statusRow.implicitWidth + 18
        radius: Theme.rSm
        color: Qt.rgba(0.06, 0.06, 0.06, 0.84)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.12)

        Behavior on opacity { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }

        Row {
            id: statusRow
            anchors.centerIn: parent
            spacing: 8
            Text { text: (Reader.currentPage + 1) + " / " + Reader.totalPages; color: "#f5f2ec"; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.DemiBold }
            Text { visible: Reader.zoomScale > 1.02; text: Math.round(Reader.zoomScale * 100) + "%"; color: Theme.accent; font.family: Theme.fontMono; font.pixelSize: 11 }
            Text { visible: Reader.neuralEffectiveEnabled; text: (readerRoot.activeSlot && readerRoot.activeSlot.isUpscaled) ? "SR ✓" : "SR …"; color: Theme.green; font.family: Theme.fontMono; font.pixelSize: 10 }
            Text { text: readerRoot.clockText; color: Theme.fgMuted; font.family: Theme.fontMono; font.pixelSize: 10 }
        }
    }

    // External Viewer Progress Floating Card
    Rectangle {
        visible: ExternalViewer.busy
        anchors.top: parent.top; anchors.right: parent.right; anchors.margins: 16
        width: 290; height: 80; radius: Theme.rMd
        color: Theme.bgElevated; border.width: 1; border.color: Theme.accentBorder; z: 30

        ColumnLayout {
            anchors.fill: parent; anchors.margins: 12; spacing: 6
            RowLayout {
                Layout.fillWidth: true
                Text { text: ExternalViewer.stage; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }
                AppButton { compact: true; variant: "ghost"; iconName: "close"; onClicked: ExternalViewer.cancel() }
            }
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: 4; radius: 2; color: Theme.bgDeep
                Rectangle {
                    anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; radius: 2; color: Theme.accent
                    width: parent.width * (ExternalViewer.totalPages > 0 ? ExternalViewer.donePages / ExternalViewer.totalPages : 0)
                }
            }
            Text { text: ExternalViewer.donePages + " / " + ExternalViewer.totalPages + " páginas"; color: Theme.fgMuted; font.family: Theme.fontMono; font.pixelSize: 10 }
        }
    }

    // TOP HUD (smooth fade, responsive compact breakpoints below 860px)
    Rectangle {
        id: topHud
        readonly property bool narrow: width < 860
        anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
        height: 54
        opacity: readerRoot.hudVisible ? 1.0 : 0.0
        visible: opacity > 0.01
        color: Theme.bgRail
        clip: true
        z: 20

        Behavior on opacity { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }

        Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.borderNormal }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: topHud.narrow ? 10 : 14
            anchors.rightMargin: topHud.narrow ? 10 : 14
            spacing: topHud.narrow ? 5 : 8

            AppButton {
                compact: true; variant: "secondary"; iconName: "arrow-left"
                text: topHud.narrow ? "" : "Voltar"
                tooltip: "Fechar leitor (Esc)"
                onClicked: Reader.close()
            }

            Text {
                text: Reader.title
                color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 13; font.weight: Font.Medium
                elide: Text.ElideRight; Layout.fillWidth: true; Layout.minimumWidth: 32
            }

            AppSelect {
                compact: true
                Layout.preferredWidth: topHud.narrow ? 124 : (topHud.width < 1020 ? 150 : 184)
                Layout.minimumWidth: 96
                model: [
                    Theme.tr("reader.singleLtr"), Theme.tr("reader.singleRtl"),
                    Theme.tr("reader.fitWidthLtr"), Theme.tr("reader.fitWidthRtl"),
                    Theme.tr("reader.doubleLtr"), Theme.tr("reader.doubleRtl"),
                    Theme.tr("reader.vertical"), Theme.tr("reader.horizontalLtr"), Theme.tr("reader.horizontalRtl")
                ]
                currentIndex: Settings.readDirection
                onActivated: function(idx) { Reader.setReadDirection(idx) }
            }

            AppButton {
                compact: true
                text: topHud.narrow ? "Dividir" : "Dividir Largas"
                tooltip: "Dividir páginas largas automaticamente"
                active: Settings.splitWidePages
                visible: !Reader.isDoubleColumn
                onClicked: Reader.toggleSplitWidePages()
            }
            AppButton { compact: true; text: "Capa"; tooltip: "Isolar primeira página"; active: Settings.displayFirstPageAlone; visible: Reader.isDoubleColumn; onClicked: Reader.toggleFirstPageAlone() }
            AppButton {
                compact: true
                iconName: Reader.autoModeActive ? "pause" : "play"
                text: topHud.narrow ? "" : "Auto"
                tooltip: "Avanço automático"
                active: Reader.autoModeActive
                onClicked: Reader.toggleAutoMode()
            }
            AppButton {
                compact: true
                iconName: "sparkles"
                text: topHud.narrow ? "" : (Reader.neuralEffectiveEnabled ? "Vulkan ON" : "Vulkan")
                tooltip: Reader.neuralEffectiveEnabled ? "Upscale Neural Vulkan: ON (U)" : "Upscale Neural Vulkan: OFF (U)"
                active: Reader.neuralEffectiveEnabled
                onClicked: Reader.toggleGalleryNeuralUpscale()
            }
            AppButton {
                compact: true
                iconName: readerRoot.isFullscreen ? "minimize" : "maximize"
                tooltip: readerRoot.isFullscreen ? "Sair da tela cheia (F11)" : "Tela cheia (F11)"
                active: readerRoot.isFullscreen
                onClicked: readerRoot.toggleFullscreenRequested()
            }
            AppButton { compact: true; iconName: "external"; tooltip: "Abrir no visualizador externo"; onClicked: Reader.openCurrentInExternalViewer() }
            AppButton { compact: true; iconName: "sliders"; tooltip: "Ajustes do leitor"; active: readerRoot.drawerOpen; onClicked: readerRoot.drawerOpen = !readerRoot.drawerOpen }
        }
    }

    // BOTTOM HUD (smooth fade + on-demand thumbnail strip pagination)
    Rectangle {
        id: bottomHud
        anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right
        height: Settings.showThumbnails ? 136 : 56
        opacity: readerRoot.hudVisible ? 1.0 : 0.0
        visible: opacity > 0.01
        color: Theme.bgRail
        z: 20

        Behavior on opacity { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }

        Rectangle { anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.borderNormal }

        ColumnLayout {
            anchors.fill: parent; anchors.margins: 10; spacing: 8

            ListView {
                id: thumbStrip
                visible: Settings.showThumbnails
                Layout.fillWidth: true; Layout.preferredHeight: 76
                orientation: ListView.Horizontal
                layoutDirection: Reader.isRtl ? Qt.RightToLeft : Qt.LeftToRight
                model: readerRoot.hudVisible && Settings.showThumbnails ? Reader.thumbnails : null
                spacing: 6; clip: true
                pixelAligned: true
                cacheBuffer: 420

                delegate: Rectangle {
                    readonly property bool cur: modelData.pageIndex === Reader.currentPage
                    width: 54; height: 74; radius: Theme.rXs
                    color: Theme.bgDeep
                    border.width: cur ? 2 : 1
                    border.color: cur ? Theme.accent : Theme.borderSubtle
                    clip: true

                    Component.onCompleted: {
                        if (!modelData.thumbUrl || modelData.thumbUrl.length === 0) {
                            Reader.requestThumbnailsForPage(modelData.pageIndex)
                        }
                    }

                    Image { anchors.fill: parent; source: modelData.thumbUrl || ""; fillMode: Image.PreserveAspectCrop; asynchronous: true; mipmap: true; sourceSize.width: 110 }
                    Rectangle {
                        anchors.right: parent.right; anchors.bottom: parent.bottom
                        width: tIdx.implicitWidth + 8; height: 15; color: cur ? Theme.accent : Qt.rgba(0, 0, 0, 0.85)
                        Text { id: tIdx; anchors.centerIn: parent; text: String(modelData.pageIndex + 1); color: cur ? Theme.accentFg : "#f5f2ec"; font.family: Theme.fontMono; font.pixelSize: 9; font.weight: Font.Bold }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Reader.goToPage(modelData.pageIndex) }
                }
            }

            RowLayout {
                Layout.fillWidth: true; spacing: 10
                Text { text: (Reader.currentPage + 1) + " / " + Reader.totalPages; color: Theme.fgBright; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 74 }
                AppSlider {
                    Layout.fillWidth: true
                    from: 0; to: Math.max(0, Reader.totalPages - 1); stepSize: 1; value: Reader.currentPage
                    onMoved: function(v) { Reader.goToPage(Math.round(v)) }
                }
                AppButton { compact: true; iconName: "minus"; onClicked: { Reader.zoomOut(); readerRoot.clampPan() } }
                Text { text: Math.round(Reader.zoomScale * 100) + "%"; color: Theme.accent; font.family: Theme.fontMono; font.pixelSize: 11; Layout.preferredWidth: 44; horizontalAlignment: Text.AlignHCenter }
                AppButton { compact: true; iconName: "plus"; onClicked: { Reader.zoomIn(); readerRoot.clampPan() } }
                AppButton { compact: true; text: "1:1"; onClicked: { Reader.resetZoom(); readerRoot.panX = 0; readerRoot.panY = 0 } }
            }
        }
    }

    // Jump-to-Page prompt (G)
    Rectangle {
        visible: readerRoot.jumpPromptOpen
        anchors.centerIn: parent
        width: 290; height: 98; radius: Theme.rMd
        color: Theme.bgElevated; border.width: 1; border.color: Theme.accentBorder; z: 40

        ColumnLayout {
            anchors.fill: parent; anchors.margins: 14; spacing: 10
            Text { text: "Ir para página (1–" + Reader.totalPages + ")"; color: Theme.fgBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.DemiBold }
            RowLayout {
                Layout.fillWidth: true; spacing: 8
                AppInput {
                    id: jumpInput
                    compact: true; clearable: false; Layout.fillWidth: true
                    onAccepted: {
                        var p = parseInt(text)
                        if (p >= 1 && p <= Reader.totalPages) Reader.goToPage(p - 1)
                        readerRoot.jumpPromptOpen = false
                        readerRoot.forceActiveFocus()
                    }
                }
                AppButton { compact: true; variant: "primary"; text: "Ir"; onClicked: jumpInput.accepted() }
            }
        }
    }

    } // end readerViewport

    ReaderSettingsDrawer {
        id: settingsDrawer
        anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.right: parent.right
        open: readerRoot.drawerOpen
        onClosed: { readerRoot.drawerOpen = false; readerRoot.forceActiveFocus() }
    }

    ContextMenuPopup {
        id: pageMenu
        parent: readerRoot
    }

    function openPageContextMenu(mx, my) {
        pageMenu.actions = [
            { label: Theme.tr("reader.reloadPage"), icon: "refresh", callback: function() { Reader.reloadPage(Reader.currentPage) } },
            { label: Theme.tr("reader.copyImage"), icon: "copy", callback: function() { Reader.copyPageToClipboard(Reader.currentPage) } },
            { label: Theme.tr("reader.saveResampled"), icon: "download", callback: function() { Reader.savePage(Reader.currentPage, false) } },
            { separator: true },
            { label: readerRoot.isFullscreen ? "Sair da Tela Cheia" : "Tela Cheia (F11)", icon: readerRoot.isFullscreen ? "minimize" : "maximize", callback: function() { readerRoot.toggleFullscreenRequested() } },
            { label: Theme.tr("action.externalViewer"), icon: "external", callback: function() { Reader.openCurrentInExternalViewer() } },
            { label: Reader.neuralEffectiveEnabled ? "Desativar Upscale Neural" : "Ativar Upscale Neural", icon: "sparkles", callback: function() { Reader.toggleGalleryNeuralUpscale() } },
            { label: "Ajustes do Leitor", icon: "sliders", callback: function() { readerRoot.drawerOpen = true } }
        ]
        pageMenu.openAt(mx, my)
    }
}
