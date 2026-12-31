///////////////////////////////////////////////////////
// Beehive: A complete SEGA Mega Drive content tool
//
// (c) 2019 Matt Phillips, Big Evil Corporation
// http://www.bigevilcorporation.co.uk
// mattphillips@mail.com
// @big_evil_corp
//
// Licensed under GPLv3, see http://www.gnu.org/licenses/gpl-3.0.html
///////////////////////////////////////////////////////

#include "StampCanvas.h"
#include "MapDrawTools.h"

#include <ion/maths/Geometry.h>
#include <ion/core/utils/STL.h>

StampCanvas::StampCanvas(wxWindow *parent, wxWindowID id, const wxPoint& pos, const wxSize& size, long style, const wxString& name)
	: SpriteCanvas(parent, id, pos, size, style, name)
{
	m_terrainCanvasPrimitive = NULL;
	m_collisionCanvasPrimitive = NULL;
	m_primitiveBezierPoints = NULL;
	m_primitiveBezierHandles = NULL;
	m_primitiveBezierNormals = NULL;
	m_highlightedBezier = NULL;
	m_currentBezier = NULL;
	m_currentBezierControlIdx = -1;
	m_currentToolType = eToolNone;
	m_stamp = NULL;
	m_stampId == InvalidStampId;
	m_terrainPrimitiveDirty = true;
	m_collisionPrimitiveDirty = true;
	m_tilesetId = InvalidTilesetId;
	m_prevButtonBits = 0;

	m_selectedOverlay = InvalidOverlayId;
	m_selectedAnimation = InvalidStampAnimId;
	std::get<0>(m_placingAnimation) = InvalidActorId;

	ClearTool();
}

StampCanvas::~StampCanvas()
{
	if (m_tileFramePrimitive)
		delete m_tileFramePrimitive;
	if (m_terrainCanvasPrimitive)
		delete m_terrainCanvasPrimitive;
	if (m_collisionCanvasPrimitive)
		delete m_collisionCanvasPrimitive;
	if (m_primitiveBezierPoints)
		delete m_primitiveBezierPoints;
	if (m_primitiveBezierHandles)
		delete m_primitiveBezierHandles;

	if (m_currentBezier)
	{
		m_currentBezier->CalculateBounds();
	}
}

void StampCanvas::Refresh(bool eraseBackground, const wxRect *rect)
{
	if (m_stamp)
	{
		//If collision tilset invalidated
		if (m_project->TerrainTilesAreInvalidated())
		{
			//Redraw collision map
			PaintCollisionStamp(*m_stamp);
		}

		//If terrain beziers invalidated
		if (m_project->TerrainBeziersAreInvalidated())
		{
			PaintTerrainBeziers(*m_stamp);
		}

		//If stamps invalidated
		if (m_project->StampsAreInvalidated())
		{
			PaintStamp(*m_stamp);
		}

		m_project->InvalidateTerrainTiles(false);
		m_project->InvalidateTerrainBeziers(false);
		m_project->InvalidateStamps(false);
	}

	if (m_terrainCanvasPrimitive && m_terrainPrimitiveDirty)
	{
		m_terrainCanvasPrimitive->GetVertexBuffer().CommitBuffer();
		m_terrainPrimitiveDirty = false;
	}

	if (m_collisionCanvasPrimitive && m_collisionPrimitiveDirty)
	{
		m_collisionCanvasPrimitive->GetVertexBuffer().CommitBuffer();
		m_collisionPrimitiveDirty = false;
	}

	SpriteCanvas::Refresh(eraseBackground, rect);
}

void StampCanvas::SetStamp(StampSetId stampSetId, StampId stampId, const ion::Vector2i& offset)
{
	if (m_tileFramePrimitive)
		delete m_tileFramePrimitive;
	if (m_terrainCanvasPrimitive)
		delete m_terrainCanvasPrimitive;
	if (m_collisionCanvasPrimitive)
		delete m_collisionCanvasPrimitive;

	m_drawOffset = offset;
	m_stampId = stampId;
	m_stampSetId = stampSetId;

	m_selectedOverlay = InvalidOverlayId;
	m_selectedAnimation = InvalidStampAnimId;

	StampSet& stampSet = m_project->GetStampSet(stampSetId);
	m_stamp = &stampSet.GetStamp(stampId);
	m_tilesetId = stampSet.GetTilesetId();
	const int width = m_stamp->GetWidth();
	const int height = m_stamp->GetHeight();
	m_canvasSize.x = width;
	m_canvasSize.y = height;

	const int tileWidth = m_project->GetPlatformConfig().tileWidth;
	const int tileHeight = m_project->GetPlatformConfig().tileHeight;

	m_tileFramePrimitive = new ion::render::Chessboard(ion::render::Chessboard::Axis::xy, ion::Vector2((float)width * (tileWidth / 2.0f), (float)height * (tileHeight / 2.0f)), width, height, true);
	m_terrainCanvasPrimitive = new ion::render::Chessboard(ion::render::Chessboard::Axis::xy, ion::Vector2((float)(width * tileWidth) / 2.0f, (float)(height * tileHeight) / 2.0f), width, height, true);
	m_collisionCanvasPrimitive = new ion::render::Chessboard(ion::render::Chessboard::Axis::xy, ion::Vector2((float)(width * tileWidth) / 2.0f, (float)(height * tileHeight) / 2.0f), width, height, true);

	PaintStamp(*m_stamp);
	PaintTerrainBeziers(*m_stamp);
	PaintCollisionStamp(*m_stamp);

	for (const auto& overlay : m_stamp->GetOverlays())
	{
		PaintPaletteOverlay(overlay.first);
	}

	for (const auto& anim : m_stamp->GetStampAnims())
	{
		PaintAnimationOverlay(*m_stamp, anim.first);
	}

	Refresh();
}

void StampCanvas::SetTool(ToolType tool)
{
	ToolType previousTool = m_currentToolType;

	ClearTool();
	m_currentToolType = tool;

	switch (previousTool)
	{
		case eToolDrawTerrainBezier:
		{
			if (m_currentBezier)
			{
				m_currentBezier->CalculateBounds();
			}
			break;
		}
	}

	//Invalidate bezier
	m_currentBezier = NULL;
	m_highlightedBezier = NULL;
	m_currentBezierControlIdx = -1;

	if (m_primitiveBezierPoints)
	{
		delete m_primitiveBezierPoints;
		m_primitiveBezierPoints = NULL;
	}

	if (m_primitiveBezierHandles)
	{
		delete m_primitiveBezierHandles;
		m_primitiveBezierHandles = NULL;
	}

	Refresh();
}

void StampCanvas::OnKeyboard(wxKeyEvent& event)
{
	if (event.GetKeyCode() == WXK_ESCAPE || event.GetKeyCode() == WXK_SPACE || event.GetKeyCode() == WXK_RETURN)
	{
		SetTool(eToolNone);
		Refresh();
	}

	SpriteCanvas::OnKeyboard(event);
}

void StampCanvas::OnMouseTileEvent(ion::Vector2i mousePos, ion::Vector2i mouseDelta, ion::Vector2i tileDelta, int buttonBits, int x, int y)
{
	if (m_stamp)
	{
		const int stampWidth = m_stamp->GetWidth();
		const int stampHeight = m_stamp->GetHeight();
		const int tileWidth = m_project->GetPlatformConfig().tileWidth;
		const int tileHeight = m_project->GetPlatformConfig().tileHeight;

		//Invert for OpenGL
		int y_inv = (stampHeight - 1 - y);

		//Check in map range
		bool inMaprange = ((x >= 0) && (x < stampWidth) && (y >= 0) && (y < stampHeight));

		TerrainTileId hoverTileId = inMaprange ? m_stamp->GetTerrainTile(x, y) : InvalidTerrainTileId;

		switch (m_currentToolType)
		{
			case eToolNone:
			{
				if (const TerrainTile* tile = m_project->GetTerrainTileset().GetTerrainTile(hoverTileId))
				{
					float radians = tile->GetAngleRadians();
					float degrees = tile->GetAngleDegrees();
					u8 angleByte = tile->GetAngleByte();
					int quadrant = ion::maths::Round(degrees / 90.0f) % 4;

					std::stringstream tipStr;
					tipStr << "Cursor: 0x" << SSTREAM_HEX2(x) << ", 0x" << SSTREAM_HEX2(y) << " (" << x << ", " << y << ")" << std::endl;
					tipStr << "Tile: 0x" << SSTREAM_HEX4(hoverTileId) << " (" << hoverTileId << ")" << std::endl;
					tipStr << "Angle: " << radians << " (deg: " << degrees << ", hex: 0x" << SSTREAM_HEX2(angleByte) << ", quadrant: " << quadrant << ")" << std::endl;
					tipStr << "Normal: " << tile->GetNormal().x << ", " << tile->GetNormal().y << std::endl;
					tipStr << "Addr: 0x" << SSTREAM_HEX8(hoverTileId * tileWidth) << std::endl;
					tipStr << "Data:" << std::endl;
					tipStr << " H: ";

					for (int i = 0; i < tileWidth; i++)
					{
						tipStr << SSTREAM_HEX2(tile->GetHeight(i)) << " ";
					}

					tipStr << std::endl;

					tipStr << " W: ";

					for (int i = 0; i < tileHeight; i++)
					{
						tipStr << SSTREAM_HEX2(tile->GetWidth(i)) << " ";
					}

					tipStr << std::endl;

					SetToolTip(tipStr.str().c_str());
				}
				else
				{
					UnsetToolTip();
				}

				break;
			}

			case eToolStampOverlay:
			{
				if (inMaprange)
				{
					if (buttonBits & eMouseLeft)
					{
						//If current coord is not inside an existing palette region
						if (m_currentToolType != eToolStampOverlay || m_selectedOverlay == InvalidOverlayId)
						{
							if (!(m_prevMouseBits & eMouseLeft))
							{
								//Start box selection
								m_boxSelectStart.x = x;
								m_boxSelectStart.y = y;
							}

							//If current box does not intersect an existing palette region
							auto FindRegionInRegion = [](const Stamp& stamp, const ion::Vector2i& topLeft, const ion::Vector2i& bottomRight)
								{
									for (const auto& it : stamp.GetOverlays())
									{
										if (ion::maths::BoxIntersectsBox(topLeft, bottomRight, it.second.topLeft, it.second.bottomRight))
											return true;
									}
									return false;
								};

							if (m_currentToolType != eToolStampOverlay || !FindRegionInRegion(*m_stamp, m_boxSelectStart, ion::Vector2i(x, y)))
							{
								//Dragging, set box end
								m_boxSelectEnd.x = x;
								m_boxSelectEnd.y = y;
							}

							//Refresh to draw box selection
							Refresh();
						}
					}
					else if ((buttonBits & eMouseRight) && (m_selectedOverlay || m_boxSelectStart.x >= 0))
					{
						wxMenu contextMenu;
						wxMenu* paletteMenu = new wxMenu();
						PaletteId paletteId = (m_selectedOverlay != InvalidOverlayId) ? m_stamp->GetOverlay(m_selectedOverlay).paletteId : m_stamp->FindPaletteAtPosition(m_boxSelectStart);
						int paletteIdx = 0;
						m_populatedPalettes.clear();

						for (const auto& palette : m_project->GetPalettes())
						{
							wxMenuItem* paletteSub = paletteMenu->Append(eContextMenuPaletteFirst + paletteIdx++, palette.second.GetName());
							paletteSub->SetCheckable(true);
							if (palette.first == paletteId)
								paletteSub->Check(true);
							m_populatedPalettes.push_back(palette.first);
						}

						if (m_selectedOverlay)
						{
							const Stamp::Overlay& region = m_stamp->GetOverlay(m_selectedOverlay);
							PaletteId paletteId = region.paletteId;
							contextMenu.Append(eContextMenuAddOverlay, "Set Palette", paletteMenu);
							contextMenu.Append(eContextMenuDeleteOverlay, "Delete Palette Region");
						}
						else
						{
							contextMenu.Append(eContextMenuAddOverlay, "Add Palette Region", paletteMenu);
						}

						contextMenu.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&StampCanvas::OnContextMenuClick, NULL, this);
						PopupMenu(&contextMenu);
					}
					else
					{
						if (m_currentToolType == eToolStampOverlay)
						{
							OverlayId overlayId = m_stamp->FindOverlayAtPosition(ion::Vector2i(x, y));
							if (overlayId != m_selectedOverlay)
							{
								m_selectedOverlay = overlayId;
								Refresh();
							}
						}
					}
				}
				break;
			}
			case eToolStampAnimation:
			{
				if (inMaprange)
				{
					m_selectedAnimation = InvalidStampAnimId;

					for (const auto& stampAnim : m_stamp->GetStampAnims())
					{
						ActorId actorId = stampAnim.second.actorId;
						SpriteSheetId spriteSheetId = stampAnim.second.spriteSheetId;
						const Actor& actor = *m_project->GetActor(actorId);
						const SpriteSheet& spriteSheet = *actor.GetSpriteSheet(spriteSheetId);
						ion::Vector2i animMin = stampAnim.second.position;
						ion::Vector2i animMax = stampAnim.second.position + ion::Vector2i(spriteSheet.GetWidthTiles() - 1, spriteSheet.GetHeightTiles() - 1);
						if (ion::maths::PointInsideBox(ion::Vector2i(x, y), animMin, animMax))
						{
							m_selectedAnimation = stampAnim.first;
							break;
						}
					}

					if (std::get<0>(m_placingAnimation) != InvalidActorId && m_selectedAnimation == InvalidStampAnimId)
					{
						ActorId actorId = std::get<0>(m_placingAnimation);
						SpriteSheetId spriteSheetId = std::get<1>(m_placingAnimation);
						AnimationId spriteAnimId = std::get<2>(m_placingAnimation);

						const Actor& actor = *m_project->GetActor(actorId);
						const SpriteSheet& spriteSheet = *actor.GetSpriteSheet(spriteSheetId);
						const SpriteAnimation& animation = *spriteSheet.GetAnimation(spriteAnimId);

						// Don't allow placement on top of existing anim
						bool existingAnim = false;

						ion::Vector2i placementMin(x, y);
						ion::Vector2i placementMax = placementMin + ion::Vector2i(spriteSheet.GetWidthTiles() - 1, spriteSheet.GetHeightTiles() - 1);

						for (const auto& stampAnim : m_stamp->GetStampAnims())
						{
							ActorId actorId = stampAnim.second.actorId;
							SpriteSheetId spriteSheetId = stampAnim.second.spriteSheetId;
							const Actor& actor = *m_project->GetActor(actorId);
							const SpriteSheet& spriteSheet = *actor.GetSpriteSheet(spriteSheetId);
							ion::Vector2i animMin = stampAnim.second.position;
							ion::Vector2i animMax = stampAnim.second.position + ion::Vector2i(spriteSheet.GetWidthTiles() - 1, spriteSheet.GetHeightTiles() - 1);
							if (ion::maths::BoxIntersectsBox(placementMin, placementMax, animMin, animMax))
							{
								existingAnim = true;
								break;
							}
						}

						if (!existingAnim)
						{
							m_placePosition.x = x;
							m_placePosition.y = y;

							if ((buttonBits & eMouseLeft) && !(m_prevButtonBits & eMouseLeft))
							{
								// Add anim to stamp
								StampAnimId stampAnimId = m_stamp->AddStampAnim(actorId, spriteSheetId, spriteAnimId, m_placePosition);

								// If not already allocated in tileset
								const StampSet& stampSet = m_project->GetStampSet(m_stampSetId);
								Tileset& tileset = m_project->GetTileset(stampSet.GetTilesetId());
								Tileset::ReservedBlock reservedBlock = tileset.GetReservedBlock(spriteAnimId);
								
								if (reservedBlock.firstTile == InvalidTileId)
								{
									// Allocate tiles
									reservedBlock = tileset.AllocateReservedBlock(spriteAnimId, spriteSheet.GetWidthTiles() * spriteSheet.GetHeightTiles());

									// Copy first frame
									std::vector<Tile*> tiles;
									for (int i = 0; i < reservedBlock.numTiles; i++)
									{
										tiles.push_back(&tileset.GetTile(reservedBlock.firstTile + i));
									}
									
									spriteSheet.CopyFrameToTilesetRowMajor(animation.m_trackSpriteFrame.GetValue(0.0f), tiles);

									tileset.RebuildHashMap();

									// Recreate tileset resources
									m_renderResources->CreateTilesetTextures();
									m_renderResources->CreateAnimationOverlay(m_stampSetId, m_stampId, stampAnimId);
									m_project->InvalidateTiles(true);
								}

								if (m_primitiveStampOverlays.find(spriteAnimId)  == m_primitiveStampOverlays.end())
								{
									// Repaint
									PaintAnimationOverlay(*m_stamp, stampAnimId);
									PaintStamp(*m_stamp);
								}
							}
						}
					}

					if (buttonBits & eMouseRight)
					{
						wxMenu contextMenu;

						if (m_selectedAnimation == InvalidStampAnimId)
						{
							wxMenu* actorMenu = new wxMenu();

							int animIdx = 0;
							m_populatedAnims.clear();
							for (const auto& actor : m_project->GetActors())
							{
								wxMenu* spriteMenu = new wxMenu();

								for (const auto& sprite : actor.second.GetSpriteSheets())
								{
									wxMenu* animMenu = new wxMenu();

									for (const auto& anim : sprite.second.GetAnimations())
									{
										animMenu->Append(eContextMenuAnimationFirst + animIdx++, anim.second.GetName());
										m_populatedAnims.push_back(std::make_tuple(actor.first, sprite.first, anim.first));
									}

									wxMenuItem* spriteItem = spriteMenu->Append(wxID_ANY, sprite.second.GetName(), animMenu);
								}

								actorMenu->Append(wxID_ANY, actor.second.GetName(), spriteMenu);
							}

							contextMenu.Append(eContextMenuPlaceStampAnimation, "Place Animation", actorMenu);
						}
						else
						{
							contextMenu.Append(eContextMenuDeleteStampAnimation, "Delete Animation");
						}

						contextMenu.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&StampCanvas::OnContextMenuClick, NULL, this);
						PopupMenu(&contextMenu);
					}

					//Refresh to draw box selection
					Refresh();
				}
				break;
			}
		}
	}

	m_prevButtonBits = buttonBits;
}

void StampCanvas::OnMousePixelEvent(ion::Vector2i mousePos, ion::Vector2i mouseDelta, ion::Vector2i tileDelta, int buttonBits, int tileX, int tileY)
{
	if (m_stamp)
	{
		const int stampWidth = m_stamp->GetWidth();
		const int stampHeight = m_stamp->GetHeight();
		const int tileWidth = m_project->GetPlatformConfig().tileWidth;
		const int tileHeight = m_project->GetPlatformConfig().tileHeight;

		//Invert for OpenGL
		ion::Vector2 mousePosF((float)mousePos.x, (float)(stampHeight * tileHeight) - (float)mousePos.y);
		int y_inv = (stampHeight - 1 - tileY);

		bool inRange = ((tileX >= 0) && (tileX < stampWidth) && (tileY >= 0) && (tileY < stampHeight));

		switch (m_currentToolType)
		{
			case eToolPaintCollisionSolid:
			{
				if (inRange)
				{
					//If clicking/dragging, paint solid collision tile
					if (buttonBits & eMouseLeft)
					{
						//Set solid tile
						u16 collisionTileFlags = m_stamp->GetCollisionTileFlags(tileX, tileY) | eCollisionTileFlagSolid;
						m_stamp->SetCollisionTileFlags(tileX, tileY, collisionTileFlags);

						//Paint to canvas
						PaintCollisionTile(m_stamp->GetTerrainTile(tileX, tileY), tileX, y_inv, collisionTileFlags);
						Refresh();
					}
					else if (buttonBits & eMouseRight)
					{
						//Clear solid tile
						u16 collisionTileFlags = m_stamp->GetCollisionTileFlags(tileX, tileY) & ~eCollisionTileFlagSolid;
						m_stamp->SetCollisionTileFlags(tileX, tileY, collisionTileFlags);

						//Paint to canvas
						PaintCollisionTile(m_stamp->GetTerrainTile(tileX, tileY), tileX, y_inv, collisionTileFlags);
						Refresh();
					}
				}

				break;
			}

			case eToolDrawTerrainBezier:
			{
				const float boxHalfExtents = 2.0f;

				//Check if touching an existing control handle
				bool redraw = false;
				if (m_currentBezier)
				{
					ion::Vector2 position;
					ion::Vector2 controlA;
					ion::Vector2 controlB;

					if (!(m_prevMouseBits & eMouseLeft))
					{
						//Not previously clicking, determine control point under cursor
						m_currentBezierControlIdx = -1;
						const int numPoints = m_currentBezier->GetNumPoints();

						for (int i = 0; i < numPoints && m_currentBezierControlIdx == -1; i++)
						{
							//Ignore first and last control handles (not drawn)
							bool modifyHandleA = (i != 0);
							bool modifyHandleB = (i != (numPoints - 1));

							m_currentBezier->GetPoint(i, position, controlA, controlB);

							const ion::Vector2 boxMinP(position.x - boxHalfExtents, position.y - boxHalfExtents);
							const ion::Vector2 boxMaxP(position.x + boxHalfExtents, position.y + boxHalfExtents);
							const ion::Vector2 boxMinA(controlA.x + position.x - boxHalfExtents, controlA.y + position.y - boxHalfExtents);
							const ion::Vector2 boxMaxA(controlA.x + position.x + boxHalfExtents, controlA.y + position.y + boxHalfExtents);
							const ion::Vector2 boxMinB(controlB.x + position.x - boxHalfExtents, controlB.y + position.y - boxHalfExtents);
							const ion::Vector2 boxMaxB(controlB.x + position.x + boxHalfExtents, controlB.y + position.y + boxHalfExtents);

							if (ion::maths::PointInsideBox(mousePosF, boxMinP, boxMaxP))
							{
								//Touching position handle
								m_currentBezierControlPos = position;
								m_currentBezierControlIdx = i;
								m_currentBezierControlHndl = eBezierPosition;
							}
							else if (modifyHandleA && ion::maths::PointInsideBox(mousePosF, boxMinA, boxMaxA))
							{
								//Touching control A handle
								m_currentBezierControlPos = controlA + position;
								m_currentBezierControlIdx = i;
								m_currentBezierControlHndl = eBezierControlA;
							}
							else if (modifyHandleB && ion::maths::PointInsideBox(mousePosF, boxMinB, boxMaxB))
							{
								//Touching control B handle
								m_currentBezierControlPos = controlB + position;
								m_currentBezierControlIdx = i;
								m_currentBezierControlHndl = eBezierControlB;
							}

							//Refresh this panel to redraw preview
							Refresh();
						}
					}

					if ((m_currentBezierControlIdx != -1))
					{
						if (buttonBits & eMouseLeft)
						{
							//Control point is under cursor, and left button is held
							m_currentBezier->GetPoint(m_currentBezierControlIdx, position, controlA, controlB);

							//Set new point/control handle position
							switch (m_currentBezierControlHndl)
							{
							case eBezierPosition:
								position = mousePosF;
								break;
							case eBezierControlA:
								controlA = mousePosF - position;
								break;
							case eBezierControlB:
								controlB = mousePosF - position;
								break;
							}

							//Set new preview pos
							m_currentBezierControlPos = mousePosF;

							//Set new point
							m_currentBezier->SetPoint(m_currentBezierControlIdx, position, controlA, controlB);
							redraw = true;
						}
						else if ((buttonBits & eMouseRight) && !(m_prevMouseBits & eMouseRight))
						{
							//Control point is under cursor, and right button was clicked
							if (m_currentBezierControlHndl == eBezierPosition)
							{
								//Remove point
								m_currentBezier->RemovePoint(m_currentBezierControlIdx);
								redraw = true;
							}
						}
					}
				}

				//If not handling a control point
				if (m_currentBezierControlIdx == -1)
				{
					if ((buttonBits & eMouseLeft) && !(m_prevMouseBits & eMouseLeft))
					{
						//If no current bezier, create new
						if (!m_currentBezier)
						{
							m_currentBezier = m_stamp->AddTerrainBezier();
						}

						//If new point is to the right of the prev, point handles -1,1 on X axis, else 1,-1
						ion::Vector2 prevPosition(0.0f, 0.0f);
						ion::Vector2 prevControlA(0.0f, 0.0f);
						ion::Vector2 prevControlB(0.0f, 0.0f);

						int numExistingPoints = m_currentBezier->GetNumPoints();

						if (numExistingPoints > 0)
						{
							m_currentBezier->GetPoint(numExistingPoints - 1, prevPosition, prevControlA, prevControlB);
						}

						const float defaultControlLen = (mousePos.x > prevPosition.x) ? 10.0f : -10.0f;

						m_currentBezier->AddPoint(ion::Vector2(mousePos.x, (stampHeight * tileHeight) - mousePos.y), ion::Vector2(-defaultControlLen, 0.0f), ion::Vector2(defaultControlLen, 0.0f));
						redraw = true;
					}
					else if ((buttonBits & eMouseRight) && !(m_prevMouseBits & eMouseRight))
					{
						//Finalise bezier
						SetTool(eToolNone);
						redraw = true;
					}
				}

				if (redraw)
				{
					//Invalidate beziers and refresh this panel
					PaintTerrainBeziers(*m_stamp);
					Refresh();
				}

				break;
			}

			case eToolSelectTerrainBezier:
			case eToolDeleteTerrainBezier:
			{
				m_currentBezier = NULL;

				//Find bezier(s) under cursor
				ion::gamekit::BezierPath* smallestBezier = NULL;
				float smallestBezierSize = ion::maths::FLOAT_MAX;
				int smallestBezierIndex = 0;

				for (int i = 0; i < m_stamp->GetNumTerrainBeziers(); i++)
				{
					ion::gamekit::BezierPath* bezier = m_stamp->GetTerrainBezier(i);

					ion::Vector2 boundsMin;
					ion::Vector2 boundsMax;

					bezier->GetBounds(boundsMin, boundsMax);

					//Ensure bounds are at least 2 tiles thick
					if ((ion::maths::Abs(boundsMax.x - boundsMin.x) / (float)tileWidth) < 2.0f)
					{
						boundsMin.x -= (float)tileWidth;
						boundsMax.x += (float)tileWidth;
					}

					if ((ion::maths::Abs(boundsMax.y - boundsMin.y) / (float)tileHeight) < 2.0f)
					{
						boundsMin.y -= (float)tileHeight;
						boundsMax.y += (float)tileHeight;
					}

					if (ion::maths::PointInsideBox(mousePosF, boundsMin, boundsMax))
					{
						//Found a bezier, check if smallest
						float size = (boundsMax - boundsMin).GetLength();

						if (size < smallestBezierSize)
						{
							smallestBezier = bezier;
							smallestBezierSize = size;
							smallestBezierIndex = i;
						}
					}
				}

				ion::gamekit::BezierPath* highlightedBezier = nullptr;
				u32 highlightedBezierIdx = 0;

				if (smallestBezier)
				{
					if (buttonBits & eMouseLeft)
					{
						if (m_currentToolType == eToolSelectTerrainBezier)
						{
							//Set current bezier
							m_currentBezier = smallestBezier;

							//Set bezier draw tool
							m_currentToolType = eToolDrawTerrainBezier;
						}
						else if (m_currentToolType == eToolDeleteTerrainBezier)
						{
							//Delete bezier
							m_stamp->RemoveTerrainBezier(smallestBezierIndex);
						}

						//Invalidate beziers and refresh this panel
						PaintTerrainBeziers(*m_stamp);
						Refresh();
					}
					else
					{
						highlightedBezier = smallestBezier;
						highlightedBezierIdx = smallestBezierIndex;
					}
				}

				//Set highlighted bezier
				if (m_highlightedBezier != highlightedBezier)
				{
					m_highlightedBezier = highlightedBezier;
					m_highlightedBezierIdx = highlightedBezierIdx;
					Refresh();
				}

				if ((buttonBits & eMouseRight) && (m_currentToolType == eToolSelectTerrainBezier) && m_highlightedBezier)
				{
					//Right-click menu
					wxMenu contextMenu;

					for (int i = 0; i < s_maxTerrainLayers; i++)
					{
						std::string label = "Terrain layer " + std::to_string(i);
						wxMenuItem* item = contextMenu.Append(eContextMenuSetTerrainLayerFirst + i, wxString(label.c_str()));
						item->SetCheckable(true);
						item->Check(m_stamp->GetTerrainBezierLayer(m_highlightedBezierIdx) == i);
					}

					wxMenuItem* item = contextMenu.Append(eContextMenuSetTerrainGenerateWidthData, "Generate width data");
					item->SetCheckable(true);
					item->Check(m_stamp->GetTerrainBezierGenerateWidth(m_highlightedBezierIdx));

					contextMenu.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&StampCanvas::OnContextMenuClick, NULL, this);
					PopupMenu(&contextMenu);
				}

				break;
			}
		}
	}
}

void StampCanvas::OnContextMenuClick(wxCommandEvent& event)
{
	if (event.GetId() >= eContextMenuSetTerrainLayerFirst && event.GetId() < eContextMenuSetTerrainLayerLast)
	{
		int layer = (event.GetId() - eContextMenuSetTerrainLayerFirst);
		m_stamp->SetTerrainBezierLayer(m_highlightedBezierIdx, layer);
	}
	else if (event.GetId() == eContextMenuSetTerrainGenerateWidthData)
	{
		m_stamp->SetTerrainBezierGenerateWidth(m_highlightedBezierIdx, event.IsChecked());
	}
	else if (event.GetId() >= eContextMenuPaletteFirst && event.GetId() < eContextMenuAnimationFirst)
	{
		PaletteId paletteId = m_populatedPalettes[event.GetId() - eContextMenuPaletteFirst];
		OverlayId overlayId = m_selectedOverlay;

		if (m_selectedOverlay != InvalidOverlayId)
		{
			Stamp::Overlay& overlay = m_stamp->GetOverlay(overlayId);
			overlay.paletteId = paletteId;
		}
		else if (m_boxSelectStart.x >= 0)
		{
			//Sanitise selection box
			ion::Vector2i boxMin = m_boxSelectStart;
			ion::Vector2i boxMax = m_boxSelectEnd;
			ion::maths::SanitiseBox(boxMin, boxMax);

			overlayId = m_stamp->AddOverlay(boxMin, boxMax, paletteId);
			m_boxSelectStart.x = -1;
		}

		if (overlayId != InvalidOverlayId)
		{
			m_renderResources->CreatePaletteOverlay(m_stampSetId, m_stampId, overlayId);
			PaintPaletteOverlay(overlayId);
			m_project->InvalidateStamps(true);
		}

		Refresh();
	}
	else if (event.GetId() == eContextMenuDeleteOverlay)
	{
		if (m_selectedOverlay != InvalidOverlayId)
		{
			m_stamp->DeleteOverlay(m_selectedOverlay);
			m_selectedOverlay = InvalidOverlayId;
			Refresh();
		}
	}
	else if (event.GetId() >= eContextMenuAnimationFirst)
	{
		m_placingAnimation = m_populatedAnims[event.GetId() - eContextMenuAnimationFirst];
	}
	else if (event.GetId() >= eContextMenuDeleteStampAnimation)
	{
		if (m_selectedAnimation != InvalidStampAnimId)
		{
			m_stamp->DeleteStampAnim(m_selectedAnimation);
			m_selectedAnimation = InvalidStampAnimId;
			Refresh();
		}
	}
}

void StampCanvas::OnRender(ion::render::Renderer& renderer, const ion::Matrix4& cameraInverseMtx, const ion::Matrix4& projectionMtx, float& z, float zOffset)
{
	if (m_stamp)
	{
		//Render tile frame
		RenderTileFrame(renderer, cameraInverseMtx, projectionMtx, z, m_tilesetId);
		z += zOffset;

		//Render palette overlays
		RenderPaletteOverlays(renderer, cameraInverseMtx, projectionMtx, z);
		z += zOffset;

		//Render animation overlays
		RenderAnimationOverlays(renderer, cameraInverseMtx, projectionMtx, z);
		z += zOffset;

		//Render preview
		RenderPreview(renderer, cameraInverseMtx, projectionMtx, z);
		z += zOffset;

		//Render anim preview
		RenderAnimPreview(renderer, cameraInverseMtx, projectionMtx, z);
		z += zOffset;

		//Render grid
		if (m_project->GetShowGrid())
		{
			RenderGrid(renderer, cameraInverseMtx, projectionMtx, z);
			z += zOffset;
		}

		//Render collision
		if (m_project->GetShowCollision())
		{
			RenderCollisionCanvas(renderer, cameraInverseMtx, projectionMtx, z);
			z += zOffset;
		}

		//Render terrain
		if (m_project->GetShowCollision())
		{
			RenderTerrainCanvas(renderer, cameraInverseMtx, projectionMtx, z);
			z += zOffset;
		}

		//Render beziers
		RenderCollisionBeziers(renderer, cameraInverseMtx, projectionMtx, z);
		z += zOffset;

		//Render selection box
		RenderBoxSelection(renderer, cameraInverseMtx, projectionMtx, z);

		z += zOffset;

		//Render overlay outlines
		RenderBoxOverlays(renderer, cameraInverseMtx, projectionMtx, z);
	}
}

void StampCanvas::RenderBoxSelection(ion::render::Renderer& renderer, const ion::Matrix4& cameraInverseMtx, const ion::Matrix4& projectionMtx, float z)
{
	if (m_boxSelectStart.x >= 0 && m_boxSelectEnd.x >= 0)
	{
		const float stampWidth = m_stamp->GetWidth();
		const float stampHeight = m_stamp->GetHeight();
		const float tileWidth = m_project->GetPlatformConfig().tileWidth;
		const float tileHeight = m_project->GetPlatformConfig().tileHeight;

		ion::render::Material* material = m_renderResources->GetMaterial(RenderResources::eMaterialFlatColour);
		const ion::Colour& colourFill = m_renderResources->GetColour(RenderResources::eColourSelected);
		const ion::Colour& colourOutline = m_renderResources->GetColour(RenderResources::eColourOutline);

		ion::render::Primitive* primitiveFill = m_renderResources->GetPrimitive(RenderResources::ePrimitiveUnitQuad);
		ion::render::Primitive* primitiveOutline = m_renderResources->GetPrimitive(RenderResources::ePrimitiveUnitLineQuad);

		//Sanitise selection box
		ion::Vector2i boxMin = m_boxSelectStart;
		ion::Vector2i boxMax = m_boxSelectEnd;
		ion::maths::SanitiseBox(boxMin, boxMax);
		boxMax.x += 1;
		boxMax.y += 1;

		const float x = ion::maths::Min(boxMin.x, boxMax.x) * tileWidth;
		const float y = ion::maths::Min(boxMin.y, boxMax.y) * tileHeight;
		const float y_inv = (stampHeight * tileHeight) - y;
		const float width = (float)abs(boxMax.x - boxMin.x) * tileWidth;
		const float height = (float)abs(boxMax.y - boxMin.y) * tileHeight;
		const ion::Vector2 mapCentre((stampWidth * tileWidth) / 2.0f, (stampHeight * tileHeight) / 2.0f);
		const ion::Vector2 boxCentre(width / 2.0f, height / 2.0f);

		ion::Vector3 boxScale(width, height, 0.0f);
		ion::Vector3 boxPos(floor((x - mapCentre.x + boxCentre.x)), floor((y_inv - mapCentre.y - boxCentre.y)), z);

		ion::Matrix4 boxMtx;
		boxMtx.SetTranslation(boxPos);
		boxMtx.SetScale(boxScale);

		// Draw fill
		renderer.SetAlphaBlending(ion::render::Renderer::AlphaBlendType::Translucent);
		material->SetDiffuseColour(colourFill);
		renderer.BindMaterial(*material, boxMtx, cameraInverseMtx, projectionMtx);
		renderer.DrawVertexBuffer(primitiveFill->GetVertexBuffer(), primitiveFill->GetIndexBuffer());
		renderer.UnbindMaterial(*material);
		renderer.SetAlphaBlending(ion::render::Renderer::AlphaBlendType::None);

		// Draw outline
		material->SetDiffuseColour(colourOutline);
		renderer.BindMaterial(*material, boxMtx, cameraInverseMtx, projectionMtx);
		renderer.SetLineWidth(2.0f);
		renderer.DrawVertexBuffer(primitiveOutline->GetVertexBuffer());
		renderer.SetLineWidth(1.0f);
		renderer.UnbindMaterial(*material);
	}
}

void StampCanvas::RenderCollisionBeziers(ion::render::Renderer& renderer, const ion::Matrix4& cameraInverseMtx, const ion::Matrix4& projectionMtx, float z)
{
	//No depth test
	renderer.SetDepthTest(ion::render::Renderer::DepthTest::Always);

	ion::render::Material* material = m_renderResources->GetMaterial(RenderResources::eMaterialFlatColour);

	const float stampWidth = m_stamp->GetWidth();
	const float stampHeight = m_stamp->GetHeight();
	const float tileWidth = m_project->GetPlatformConfig().tileWidth;
	const float tileHeight = m_project->GetPlatformConfig().tileHeight;

	ion::Matrix4 bezierMatrix;
	bezierMatrix.SetTranslation(ion::Vector3(-(stampWidth * tileWidth) / 2.0f, -(stampHeight * tileHeight) / 2.0f, z));

	//Draw curves
	if (m_primitiveBeziers.size() > 0)
	{
		material->SetDiffuseColour(ion::Colour(1.0f, 0.4f, 0.4f, 1.0f));
		renderer.BindMaterial(*material, bezierMatrix, cameraInverseMtx, projectionMtx);
		renderer.SetLineWidth(3.0f);

		for (int i = 0; i < m_primitiveBeziers.size(); i++)
		{
			renderer.DrawVertexBuffer(m_primitiveBeziers[i]->GetVertexBuffer());
		}

		renderer.SetLineWidth(1.0f);
		renderer.UnbindMaterial(*material);
	}

	//Draw curve points
	if (m_primitiveBezierPoints)
	{
		material->SetDiffuseColour(ion::Colour(1.0f, 1.0f, 1.0f, 1.0f));
		renderer.BindMaterial(*material, bezierMatrix, cameraInverseMtx, projectionMtx);
		renderer.SetLineWidth(2.0f);
		renderer.DrawVertexBuffer(m_primitiveBezierPoints->GetVertexBuffer());
		renderer.SetLineWidth(1.0f);
		renderer.UnbindMaterial(*material);
	}

	//Draw curve control handles
	if (m_primitiveBezierHandles)
	{
		material->SetDiffuseColour(ion::Colour(1.0f, 0.6f, 0.6f, 1.0f));
		renderer.BindMaterial(*material, bezierMatrix, cameraInverseMtx, projectionMtx);
		renderer.SetLineWidth(2.0f);
		renderer.DrawVertexBuffer(m_primitiveBezierHandles->GetVertexBuffer());
		renderer.SetLineWidth(1.0f);
		renderer.UnbindMaterial(*material);
	}

	//Draw normals
	if (m_primitiveBezierNormals)
	{
		material->SetDiffuseColour(ion::Colour(1.0f, 1.0f, 0.0f, 1.0f));
		renderer.BindMaterial(*material, bezierMatrix, cameraInverseMtx, projectionMtx);
		renderer.SetLineWidth(2.0f);
		renderer.DrawVertexBuffer(m_primitiveBezierNormals->GetVertexBuffer());
		renderer.SetLineWidth(1.0f);
		renderer.UnbindMaterial(*material);
	}

	//Draw selected handle
	if (m_currentBezierControlIdx != -1)
	{
		ion::render::Primitive* primitive = m_renderResources->GetPrimitive(RenderResources::ePrimitiveTileQuad);
		const ion::Colour& colour = m_renderResources->GetColour(RenderResources::eColourSelected);

		renderer.SetAlphaBlending(ion::render::Renderer::AlphaBlendType::Translucent);
		material->SetDiffuseColour(colour);

		const float x = m_currentBezierControlPos.x;
		const float y = m_currentBezierControlPos.y;
		const float width = m_currentBezierControlHndl == eBezierPosition ? 1.0f : 0.5f;
		const float height = m_currentBezierControlHndl == eBezierPosition ? 1.0f : 0.5f;

		ion::Vector3 previewScale(width, height, 1.0f);
		ion::Matrix4 previewMtx;
		ion::Vector3 previewPos(x, y, z);
		previewMtx.SetTranslation(previewPos);
		previewMtx.SetScale(previewScale);

		renderer.BindMaterial(*material, previewMtx * bezierMatrix, cameraInverseMtx, projectionMtx);
		renderer.DrawVertexBuffer(primitive->GetVertexBuffer(), primitive->GetIndexBuffer());
		renderer.UnbindMaterial(*material);

		renderer.SetAlphaBlending(ion::render::Renderer::AlphaBlendType::None);
	}

	//Draw selected bezier
	if (m_highlightedBezier)
	{
		ion::render::Primitive* primitive = m_renderResources->GetPrimitive(RenderResources::ePrimitiveTileQuad);
		const ion::Colour& colour = m_renderResources->GetColour(RenderResources::eColourSelected);

		renderer.SetAlphaBlending(ion::render::Renderer::AlphaBlendType::Translucent);
		material->SetDiffuseColour(colour);

		ion::Vector2 boundsMin;
		ion::Vector2 boundsMax;

		m_highlightedBezier->GetBounds(boundsMin, boundsMax);

		//Ensure bounds are at least 2 tiles thick
		if ((ion::maths::Abs(boundsMax.x - boundsMin.x) / (float)tileWidth) < 2.0f)
		{
			boundsMin.x -= (float)tileWidth;
			boundsMax.x += (float)tileWidth;
		}

		if ((ion::maths::Abs(boundsMax.y - boundsMin.y) / (float)tileHeight) < 2.0f)
		{
			boundsMin.y -= (float)tileHeight;
			boundsMax.y += (float)tileHeight;
		}

		ion::Vector2 size = boundsMax - boundsMin;

		const float x = boundsMin.x + (size.x / 2.0f);
		const float y = boundsMin.y + (size.y / 2.0f);

		ion::Vector3 previewScale(size.x / (float)tileWidth, size.y / (float)tileWidth, 1.0f);
		ion::Matrix4 previewMtx;
		ion::Vector3 previewPos(x, y, z);
		previewMtx.SetTranslation(previewPos);
		previewMtx.SetScale(previewScale);

		renderer.BindMaterial(*material, previewMtx * bezierMatrix, cameraInverseMtx, projectionMtx);
		renderer.DrawVertexBuffer(primitive->GetVertexBuffer(), primitive->GetIndexBuffer());
		renderer.UnbindMaterial(*material);

		renderer.SetAlphaBlending(ion::render::Renderer::AlphaBlendType::None);
	}

	renderer.SetDepthTest(ion::render::Renderer::DepthTest::LessOrEqual);
}

void StampCanvas::RenderTerrainCanvas(ion::render::Renderer& renderer, const ion::Matrix4& cameraInverseMtx, const ion::Matrix4& projectionMtx, float z)
{
	if (m_terrainCanvasPrimitive)
	{
		//No depth test (stops grid cells Z fighting)
		renderer.SetDepthTest(ion::render::Renderer::DepthTest::Always);

		renderer.SetAlphaBlending(ion::render::Renderer::AlphaBlendType::Translucent);

		//Draw terrain heightmaps
		{
			ion::render::Material* material = m_renderResources->GetMaterial(RenderResources::eMaterialTerrainTilesetHeight);
			material->SetDiffuseColour(ion::Colour(1.0f, 1.0f, 1.0f, 1.0f));
			renderer.BindMaterial(*material, ion::Matrix4(), cameraInverseMtx, projectionMtx);
			renderer.DrawVertexBuffer(m_terrainCanvasPrimitive->GetVertexBuffer(), m_terrainCanvasPrimitive->GetIndexBuffer());
			renderer.UnbindMaterial(*material);
		}

		//Draw terrain widthmaps
		{
			ion::render::Material* material = m_renderResources->GetMaterial(RenderResources::eMaterialTerrainTilesetWidth);
			material->SetDiffuseColour(ion::Colour(1.0f, 1.0f, 1.0f, 1.0f));
			renderer.BindMaterial(*material, ion::Matrix4(), cameraInverseMtx, projectionMtx);
			renderer.DrawVertexBuffer(m_terrainCanvasPrimitive->GetVertexBuffer(), m_terrainCanvasPrimitive->GetIndexBuffer());
			renderer.UnbindMaterial(*material);
		}

		renderer.SetAlphaBlending(ion::render::Renderer::AlphaBlendType::None);

		renderer.SetDepthTest(ion::render::Renderer::DepthTest::LessOrEqual);
	}
}

void StampCanvas::RenderCollisionCanvas(ion::render::Renderer& renderer, const ion::Matrix4& cameraInverseMtx, const ion::Matrix4& projectionMtx, float z)
{
	if (m_collisionCanvasPrimitive)
	{
		//No depth test (stops grid cells Z fighting)
		renderer.SetDepthTest(ion::render::Renderer::DepthTest::Always);

		ion::render::Material* material = m_renderResources->GetMaterial(RenderResources::eMaterialCollisionTypes);

		//Draw map
		renderer.SetAlphaBlending(ion::render::Renderer::AlphaBlendType::Translucent);
		material->SetDiffuseColour(ion::Colour(1.0f, 1.0f, 1.0f, 1.0f));
		renderer.BindMaterial(*material, ion::Matrix4(), cameraInverseMtx, projectionMtx);
		renderer.DrawVertexBuffer(m_collisionCanvasPrimitive->GetVertexBuffer(), m_collisionCanvasPrimitive->GetIndexBuffer());
		renderer.UnbindMaterial(*material);
		renderer.SetAlphaBlending(ion::render::Renderer::AlphaBlendType::None);

		renderer.SetDepthTest(ion::render::Renderer::DepthTest::LessOrEqual);
	}
}

void StampCanvas::RenderBoxOverlays(ion::render::Renderer& renderer, const ion::Matrix4& cameraInverseMtx, const ion::Matrix4& projectionMtx, float z)
{
	if (m_stamp)
	{
		const ion::Vector2i tileSizePx(m_project->GetPlatformConfig().tileWidth, m_project->GetPlatformConfig().tileHeight);
		const ion::Vector2i stampSizePx = ion::Vector2i(m_stamp->GetWidth(), m_stamp->GetHeight()) * tileSizePx;

		ion::render::Material* material = m_renderResources->GetMaterial(RenderResources::eMaterialFlatColour);
		const ion::Colour& outlineColour = m_renderResources->GetColour(RenderResources::eColourOutline);
		ion::render::Primitive* primitiveOutline = m_renderResources->GetPrimitive(RenderResources::ePrimitiveUnitLineQuad);

		ion::render::Shader* shader = m_renderResources->GetShader(RenderResources::eShaderFlatColour);
		ion::render::Shader::ParamHndl<ion::Matrix4> worldViewProjParam = shader->CreateParamHndl<ion::Matrix4>("gWorldViewProjectionMatrix");
		ion::render::Shader::ParamHndl<ion::Colour> diffuseParam = shader->CreateParamHndl<ion::Colour>("gDiffuseColour");

		renderer.BindMaterial(*material, ion::Matrix4(), cameraInverseMtx, projectionMtx);

		auto DrawOutline = [&](const ion::Vector2i& topLeftTiles, const ion::Vector2i& bottomRightTiles, bool selected)
			{
				//Draw on top of grid
				const float outlineZOffset = 0.1f;
				ion::Matrix4 worldViewProjMtx = drawtools::CalcBoxDrawMatrix(topLeftTiles * tileSizePx, bottomRightTiles * tileSizePx, stampSizePx, z + outlineZOffset) * cameraInverseMtx * projectionMtx;

				//Outline
				worldViewProjParam.SetValue(worldViewProjMtx);

				if (selected)
				{
					diffuseParam.SetValue(ion::Colour(1.0f, 0.0f, 0.0f, 1.0f));
					renderer.SetLineWidth(3.0f);
				}
				else
				{
					diffuseParam.SetValue(outlineColour);
					renderer.SetLineWidth(2.0f);
				}

				renderer.DrawVertexBuffer(primitiveOutline->GetVertexBuffer());
				renderer.SetLineWidth(1.0f);
			};

		if (m_currentToolType == eToolStampOverlay)
		{
			const Stamp::Overlay* selectedRegion = (m_selectedOverlay != InvalidOverlayId) ? &m_stamp->GetOverlay(m_selectedOverlay) : nullptr;

			for (const auto& region : m_stamp->GetOverlays())
			{
				DrawOutline(region.second.topLeft, region.second.bottomRight + ion::Vector2i(1, 1), selectedRegion && region.second.topLeft == selectedRegion->topLeft);
			}
		}
		else if (m_currentToolType == eToolStampAnimation)
		{
			for (const auto& anim : m_stamp->GetStampAnims())
			{
				const Actor& actor = *m_project->GetActor(anim.second.actorId);
				const SpriteSheet& sheet = *actor.GetSpriteSheet(anim.second.spriteSheetId);
				DrawOutline(anim.second.position, anim.second.position + ion::Vector2i(sheet.GetWidthTiles(), sheet.GetHeightTiles()), anim.first == m_selectedAnimation);
			}
		}

		renderer.UnbindMaterial(*material);
	}
}

void StampCanvas::RenderPaletteOverlays(ion::render::Renderer& renderer, const ion::Matrix4& cameraInverseMtx, const ion::Matrix4& projectionMtx, float z)
{
	const int tileWidth = m_project->GetPlatformConfig().tileWidth;
	const int tileHeight = m_project->GetPlatformConfig().tileHeight;
	const ion::Vector2i tileSizePx(m_project->GetPlatformConfig().tileWidth, m_project->GetPlatformConfig().tileHeight);
	const ion::Vector2i stampSizePx = ion::Vector2i(m_stamp->GetWidth(), m_stamp->GetHeight()) * tileSizePx;

	for (const auto& region : m_stamp->GetOverlays())
	{
		ion::render::Primitive* primitive = m_primitiveStampOverlays[region.first];
		ion::render::Material* material = m_renderResources->GetMaterial(m_stampId, region.first);
		material->SetDiffuseColour(ion::Colour(1.0f, 1.0f, 1.0f, 1.0f));

		int width = (region.second.bottomRight.x - region.second.topLeft.x + 1) * tileWidth;
		int height = (region.second.bottomRight.y - region.second.topLeft.y + 1) * tileHeight;

		const float y_inv = stampSizePx.y - (region.second.topLeft.y * tileHeight);
		const ion::Vector2 mapCentre(stampSizePx.x / 2.0f, stampSizePx.y / 2.0f);
		const ion::Vector2 boxCentre(width / 2.0f, height / 2.0f);
		ion::Vector3 boxScale(width, height, 0.0f);
		ion::Vector3 boxPos((region.second.topLeft.x * tileWidth) - mapCentre.x + boxCentre.x, y_inv - mapCentre.y - boxCentre.y, z);

		ion::Matrix4 boxMtx;
		boxMtx.SetTranslation(boxPos);

		renderer.BindMaterial(*material, boxMtx, cameraInverseMtx, projectionMtx);
		renderer.DrawVertexBuffer(primitive->GetVertexBuffer(), primitive->GetIndexBuffer());
		renderer.UnbindMaterial(*material);
	}
}

void StampCanvas::RenderAnimationOverlays(ion::render::Renderer& renderer, const ion::Matrix4& cameraInverseMtx, const ion::Matrix4& projectionMtx, float z)
{
	const int tileWidth = m_project->GetPlatformConfig().tileWidth;
	const int tileHeight = m_project->GetPlatformConfig().tileHeight;
	const ion::Vector2i tileSizePx(m_project->GetPlatformConfig().tileWidth, m_project->GetPlatformConfig().tileHeight);
	const ion::Vector2i stampSizePx = ion::Vector2i(m_stamp->GetWidth(), m_stamp->GetHeight()) * tileSizePx;

	for (const auto& stampAnim : m_stamp->GetStampAnims())
	{
		ActorId actorId = stampAnim.second.actorId;
		SpriteSheetId spriteSheetId = stampAnim.second.spriteSheetId;
		const Actor& actor = *m_project->GetActor(actorId);
		const SpriteSheet& sheet = *actor.GetSpriteSheet(spriteSheetId);
		const ion::Vector2i& position = stampAnim.second.position;

		ion::render::Primitive* primitive = m_primitiveStampOverlays[stampAnim.second.spriteAnimId];
		ion::render::Material* material = m_renderResources->GetMaterial(m_stampId, stampAnim.second.spriteAnimId);
		material->SetDiffuseColour(ion::Colour(1.0f, 1.0f, 1.0f, 1.0f));

		int width = sheet.GetWidthTiles() * tileWidth;
		int height = sheet.GetHeightTiles() * tileHeight;

		const float y_inv = stampSizePx.y - (position.y * tileHeight);
		const ion::Vector2 mapCentre(stampSizePx.x / 2.0f, stampSizePx.y / 2.0f);
		const ion::Vector2 boxCentre(width / 2.0f, height / 2.0f);
		ion::Vector3 boxScale(width, height, 0.0f);
		ion::Vector3 boxPos((position.x * tileWidth) - mapCentre.x + boxCentre.x, y_inv - mapCentre.y - boxCentre.y, z);

		ion::Matrix4 boxMtx;
		boxMtx.SetTranslation(boxPos);

		renderer.BindMaterial(*material, boxMtx, cameraInverseMtx, projectionMtx);
		renderer.DrawVertexBuffer(primitive->GetVertexBuffer(), primitive->GetIndexBuffer());
		renderer.UnbindMaterial(*material);
	}
}

void StampCanvas::RenderAnimPreview(ion::render::Renderer& renderer, const ion::Matrix4& cameraInverseMtx, const ion::Matrix4& projectionMtx, float z)
{
	if (std::get<0>(m_placingAnimation) != InvalidActorId && m_selectedAnimation == InvalidStampAnimId)
	{
		ActorId actorId = std::get<0>(m_placingAnimation);
		SpriteSheetId spriteSheetId = std::get<1>(m_placingAnimation);
		AnimationId animId = std::get<2>(m_placingAnimation);
		const ion::Vector2i& position = m_placePosition;

		const float stampWidth = m_stamp->GetWidth();
		const float stampHeight = m_stamp->GetHeight();
		const float tileWidth = m_project->GetPlatformConfig().tileWidth;
		const float tileHeight = m_project->GetPlatformConfig().tileHeight;

		const ion::Colour& outlineColour = m_renderResources->GetColour(RenderResources::eColourOutline);
		ion::render::Primitive* primitiveOutline = m_renderResources->GetPrimitive(RenderResources::ePrimitiveUnitLineQuad);
		ion::render::Primitive* primitiveSprite = m_renderResources->GetPrimitive(RenderResources::ePrimitiveUnitQuad);
		ion::render::Material* material = m_renderResources->GetMaterial(RenderResources::eMaterialFlatColour);

		const Actor& actor = *m_project->GetActor(actorId);
		const SpriteSheet& spriteSheet = *actor.GetSpriteSheet(spriteSheetId);
		const SpriteAnimation& animation = *spriteSheet.GetAnimation(animId);

		int firstFrameIdx = animation.m_trackSpriteFrame.GetValue(0.0f);

		ion::Vector2i boxStartPx(position.x * tileWidth, position.y * tileHeight);
		ion::Vector2i boxEndPx((position.x + spriteSheet.GetWidthTiles()) * tileWidth, (position.y + spriteSheet.GetHeightTiles()) * tileHeight);
		ion::Vector2i canvasSizePx(stampWidth * tileWidth, stampHeight * tileHeight);
		ion::Matrix4 previewMtx = drawtools::CalcBoxDrawMatrix(boxStartPx, boxEndPx, canvasSizePx, z, true);

		//Render overlay
		renderer.SetAlphaBlending(ion::render::Renderer::AlphaBlendType::Translucent);
		renderer.SetFaceCulling(ion::render::Renderer::CullingMode::None);
		material->SetDiffuseColour(outlineColour);

		renderer.BindMaterial(*material, previewMtx, cameraInverseMtx, projectionMtx);
		renderer.SetLineWidth(3.0f);
		renderer.DrawVertexBuffer(primitiveOutline->GetVertexBuffer());
		renderer.SetLineWidth(1.0f);
		renderer.UnbindMaterial(*material);

		//Render spriteSheet
		RenderResources::SpriteSheetRenderResources* spriteSheetResources = m_renderResources->GetSpriteSheetResources(spriteSheetId);
		ion::debug::Assert(spriteSheetResources, "StampCanvas::RenderAnimations() - Missing spriteSheet render resources");
		ion::debug::Assert(spriteSheetResources->m_frames.size() > 0, "StampCanvas::RenderAnimations() - SpriteSheet contains no frames");

		//ion::render::Primitive* spriteSheetPrimitive = spriteSheetResources->m_primitive;
		ion::render::Material* spriteSheetMaterial = spriteSheetResources->m_frames[firstFrameIdx].material;
		spriteSheetMaterial->SetDiffuseColour(ion::Colour(1.0f, 1.0f, 1.0f, 1.0f));

		renderer.BindMaterial(*spriteSheetMaterial, previewMtx, cameraInverseMtx, projectionMtx);
		renderer.DrawVertexBuffer(primitiveSprite->GetVertexBuffer(), primitiveSprite->GetIndexBuffer());
		renderer.UnbindMaterial(*spriteSheetMaterial);

		renderer.SetAlphaBlending(ion::render::Renderer::AlphaBlendType::None);
		renderer.SetFaceCulling(ion::render::Renderer::CullingMode::CounterClockwise);
	}
}

void StampCanvas::PaintStamp(const Stamp& stamp)
{
	const int width = m_stamp->GetWidth();
	const int height = m_stamp->GetHeight();

	for (int x = 0; x < width; x++)
	{
		for (int y = 0; y < height; y++)
		{
			TileId tileId = m_stamp->GetTile(x, y);
			u32 tileFlags = m_stamp->GetTileFlags(x, y);
			int y_inv = height - 1 - y;

			//Set texture coords for cell
			ion::render::TexCoord coords[4];
			m_renderResources->GetTileTexCoords(m_tilesetId, tileId, coords, tileFlags);
			m_tileFramePrimitive->SetTexCoords((y_inv * width) + x, coords);
		}
	}

	m_tileFramePrimitive->GetVertexBuffer().CommitBuffer();
}

void StampCanvas::PaintCollisionStamp(const Stamp& stamp)
{
	int width = stamp.GetWidth();
	int height = stamp.GetHeight();

	//Paint all collision tiles
	for (int y = 0; y < height; y++)
	{
		for (int x = 0; x < width; x++)
		{
			//Get terrain tile and collision flags
			TerrainTileId terrainTileId = stamp.GetTerrainTile(x, y);
			u16 collisionFlags = stamp.GetCollisionTileFlags(x, y);

			//Invert Y for OpenGL
			int yInv = height - 1 - y;

			//Paint tile
			PaintCollisionTile(terrainTileId, x, yInv, collisionFlags);
		}
	}
}

void StampCanvas::PaintCollisionTile(TerrainTileId terrainTileId, int x, int y, u16 collisionFlags)
{
	//Set texture coords for terrain cell
	ion::render::TexCoord coords[4];
	m_renderResources->GetTerrainTileTexCoords(terrainTileId, coords);
	m_terrainCanvasPrimitive->SetTexCoords((y * m_canvasSize.x) + x, coords);
	m_terrainPrimitiveDirty = true;

	//Set texture coords for collision cell
	m_renderResources->GetCollisionTypeTexCoords(collisionFlags, coords);
	m_collisionCanvasPrimitive->SetTexCoords((y * m_canvasSize.x) + x, coords);
	m_collisionPrimitiveDirty = true;
}

void StampCanvas::PaintPaletteOverlay(OverlayId overlayId)
{
	auto& it = m_primitiveStampOverlays.find(overlayId);
	if (it != m_primitiveStampOverlays.end())
	{
		delete it->second;
		m_primitiveStampOverlays.erase(it);
	}

	const Stamp::Overlay& overlay = m_stamp->GetOverlay(overlayId);
	const int tileWidth = m_project->GetPlatformConfig().tileWidth;
	const int tileHeight = m_project->GetPlatformConfig().tileHeight;
	const int width = overlay.bottomRight.x - overlay.topLeft.x + 1;
	const int height = overlay.bottomRight.y - overlay.topLeft.y + 1;

	ion::render::Chessboard* primitive = new ion::render::Chessboard(ion::render::Chessboard::Axis::xy, ion::Vector2((float)width * (tileWidth / 2.0f), (float)height * (tileHeight / 2.0f)), width, height, true);

	for (int x = 0; x < width; x++)
	{
		for (int y = 0; y < height; y++)
		{
			int tileX = overlay.topLeft.x + x;
			int tileY = overlay.topLeft.y + y;
			u32 tileFlags = m_stamp->GetTileFlags(tileX, tileY);
			int y_inv = height - 1 - y;

			//Set texture coords for cell
			ion::render::TexCoord coords[4];
			m_renderResources->GetTileTexCoords(overlayId, x, y, coords, tileFlags);
			primitive->SetTexCoords((y_inv * width) + x, coords);
		}
	}

	primitive->GetVertexBuffer().CommitBuffer();
	m_primitiveStampOverlays.insert(std::make_pair(overlayId, primitive));
}

void StampCanvas::PaintAnimationOverlay(const Stamp& stamp, StampAnimId animId)
{
	const Stamp::StampAnim& overlay = stamp.GetStampAnim(animId);

	auto& it = m_primitiveStampOverlays.find(overlay.spriteAnimId);
	if (it != m_primitiveStampOverlays.end())
	{
		delete it->second;
		m_primitiveStampOverlays.erase(it);
	}

	const Actor* actor = m_project->GetActor(overlay.actorId);
	const SpriteSheet* sheet = actor->GetSpriteSheet(overlay.spriteSheetId);

	const int tileWidth = m_project->GetPlatformConfig().tileWidth;
	const int tileHeight = m_project->GetPlatformConfig().tileHeight;
	const int width = sheet->GetWidthTiles();
	const int height = sheet->GetHeightTiles();

	ion::render::Chessboard* primitive = new ion::render::Chessboard(ion::render::Chessboard::Axis::xy, ion::Vector2((float)width * (tileWidth / 2.0f), (float)height * (tileHeight / 2.0f)), width, height, true);

	for (int x = 0; x < width; x++)
	{
		for (int y = 0; y < height; y++)
		{
			int tileX = overlay.position.x + x;
			int tileY = overlay.position.y + y;
			int y_inv = height - 1 - y;

			//Set texture coords for cell
			ion::render::TexCoord coords[4];
			m_renderResources->GetTileTexCoords(overlay.spriteAnimId, x, y, coords, 0);
			primitive->SetTexCoords((y_inv * width) + x, coords);
		}
	}

	primitive->GetVertexBuffer().CommitBuffer();
	m_primitiveStampOverlays.insert(std::make_pair(overlay.spriteAnimId, primitive));
}

void StampCanvas::PaintTerrainBeziers(const Stamp& stamp)
{
	for (int i = 0; i < m_primitiveBeziers.size(); i++)
	{
		delete m_primitiveBeziers[i];
	}

	m_primitiveBeziers.clear();

	if (m_primitiveBezierPoints)
	{
		delete m_primitiveBezierPoints;
		m_primitiveBezierPoints = NULL;
	}

	if (m_primitiveBezierHandles)
	{
		delete m_primitiveBezierHandles;
		m_primitiveBezierHandles = NULL;
	}

	if (m_primitiveBezierNormals)
	{
		delete m_primitiveBezierNormals;
		m_primitiveBezierNormals = NULL;
	}

	for (int i = 0; i < stamp.GetNumTerrainBeziers(); i++)
	{
		const ion::gamekit::BezierPath* bezier = stamp.GetTerrainBezier(i);
		m_primitiveBeziers.push_back(m_renderResources->CreateBezierPrimitive(*bezier));
	}

	if (m_currentBezier && m_currentBezier->GetNumPoints() > 0)
	{
		m_primitiveBezierPoints = m_renderResources->CreateBezierPointsPrimitive(*m_currentBezier, 2.0f);
		m_primitiveBezierHandles = m_renderResources->CreateBezierHandlesPrimitive(*m_currentBezier, 1.0f);
		m_primitiveBezierNormals = m_renderResources->CreateBezierNormalsPrimitive(*m_currentBezier, 10.0f, 10.0f);
	}
}

void StampCanvas::ClearTool()
{
	// Clear tool data
	m_currentToolType = eToolNone;
	m_boxSelection = false;
	m_boxSelectStart.x = -1;
	m_boxSelectStart.y = -1;
	m_boxSelectEnd.x = -1;
	m_boxSelectEnd.y = -1;
	std::get<0>(m_placingAnimation) = InvalidActorId;
	m_selectedOverlay = InvalidOverlayId;
	m_selectedAnimation = InvalidStampAnimId;
}