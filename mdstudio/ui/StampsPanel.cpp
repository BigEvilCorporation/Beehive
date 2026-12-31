///////////////////////////////////////////////////////
// Beehive: A complete SEGA Mega Drive content tool
//
// (c) 2016 Matt Phillips, Big Evil Corporation
// http://www.bigevilcorporation.co.uk
// mattphillips@mail.com
// @big_evil_corp
//
// Licensed under GPLv3, see http://www.gnu.org/licenses/gpl-3.0.html
///////////////////////////////////////////////////////

#include "StampsPanel.h"
#include "MainWindow.h"
#include "SpriteAnimEditorDialog.h"
#include "UpdateStampDialog.h"
#include "EditStampCollisionDialog.h"

#include <wx/menu.h>
#include <wx/filedlg.h>
#include <wx/msgdlg.h>
#include <wx/textdlg.h>

#include <ion/core/utils/STL.h>

StampsPanel::StampsPanel(wxWindow* parent, wxWindowID winid, const wxPoint& pos, const wxSize& size, long style)
	: ViewPanel(parent, winid, pos, size, style)
{
	m_selectedStamp = InvalidStampId;
	m_hoverStamp = InvalidStampId;
	m_stampToSubstitute = InvalidStampId;
	m_stampSetId = InvalidStampSetId;
	m_mode = eModeSelect;

	//Custom zoom/pan handling
	EnableZoom(false);
	EnableScroll(true);
	EnablePan(false);
}

StampsPanel::~StampsPanel()
{

}

void StampsPanel::SetupRendering(MainWindow* mainWindow, Project* project, ion::render::Renderer* renderer, wxGLContext* glContext, RenderResources* renderResources)
{
	m_selectableUnitSize.x = project->GetPlatformConfig().tileWidth * project->GetPlatformConfig().stampWidth;
	m_selectableUnitSize.y = project->GetPlatformConfig().tileHeight * project->GetPlatformConfig().stampHeight;

	ViewPanel::SetupRendering(mainWindow, project, renderer, glContext, renderResources);
}

void StampsPanel::SetStampSetId(StampSetId stampSetId)
{
	m_stampSetId = stampSetId;
	m_selectedStamp = InvalidStampId;
	m_hoverStamp = InvalidStampId;
	InitPanel();
	Refresh();
}

StampSetId StampsPanel::GetStampSetId() const
{
	if (m_stampSetId == InvalidStampSetId)
	{
		// TODO: Just get from editing map for now, but this should be cleaned up
		return m_project->GetEditingMap().GetStampSetId();
	}
	else
	{
		return m_stampSetId;
	}
}

StampSet& StampsPanel::GetStampSet()
{
	return m_project->GetStampSet(GetStampSetId());
}

const StampSet& StampsPanel::GetStampSet() const
{
	return m_project->GetStampSet(GetStampSetId());
}

void StampsPanel::OnMouseTileEvent(ion::Vector2i mousePos, ion::Vector2i mouseDelta, ion::Vector2i tileDelta, int buttonBits, int x, int y)
{
	StampId selectedStamp = InvalidStampId;
	ion::Vector2i stampTopLeft;

	//If in range, get stamp under mouse cursor
	if(x >= 0 && y >= 0 && x < m_canvasSize.x && y < m_canvasSize.y)
	{
		//TODO: Per-tile stamp map
		//Brute force search for stamp ID
		ion::Vector2i mousePos(x, y);

		for(int i = 0; i < m_stampPosMap.size() && selectedStamp == InvalidStampId; i++)
		{
			StampId stampId = m_stampPosMap[i].first;
			if (stampId != InvalidStampId)
			{
				const Stamp& stamp = GetStampSet().GetStamp(stampId);
				stampTopLeft = m_stampPosMap[i].second;
				const ion::Vector2i& stampBottomRight = stampTopLeft + ion::Vector2i(stamp.GetWidth(), stamp.GetHeight());
				if (mousePos.x >= stampTopLeft.x && mousePos.y >= stampTopLeft.y
					&& mousePos.x < stampBottomRight.x && mousePos.y < stampBottomRight.y)
				{
					selectedStamp = stampId;
				}
			}
		}
	}

	//Set mouse hover stamp
	m_hoverStamp = selectedStamp;
	m_hoverStampPos = stampTopLeft;

	if (buttonBits == 0)
	{
		const int tileWidth = m_project->GetPlatformConfig().tileWidth;
		const int tileHeight = m_project->GetPlatformConfig().tileHeight;

		if (selectedStamp != InvalidStampId)
		{
			const Stamp& stamp = GetStampSet().GetStamp(selectedStamp);
			std::stringstream tipStr;
			tipStr << "Stamp " << stamp.GetName() << std::endl;
			tipStr << "Index 0x" << SSTREAM_HEX4(selectedStamp) << " (" << selectedStamp << ")" << std::endl;
			tipStr << "Size: " << stamp.GetWidth() << ", " << stamp.GetHeight() << std::endl;
			tipStr << "Addr: 0x" << SSTREAM_HEX8(selectedStamp * tileWidth * tileHeight * 2) << std::endl;
			SetToolTip(tipStr.str().c_str());
		}
		else
		{
			UnsetToolTip();
		}
	}

	if((buttonBits & eMouseLeft) && !(m_prevMouseBits & eMouseLeft))
	{
		//Left click, set current stamp
		m_selectedStamp = selectedStamp;
		m_selectedStampPos = stampTopLeft;

		if(m_mode == eModeSelect)
		{
			//Set as current painting stamp
			m_project->SetPaintStamp(selectedStamp);

			//Set stamp paint tool
			m_mainWindow->SetMapTool(eToolPaintStamp);
		}
		else if(m_mode == eModeSubstitute)
		{
			if (m_stampToSubstitute != InvalidStampId && m_selectedStamp != InvalidStampId && m_stampToSubstitute != m_selectedStamp)
			{
				const Stamp& stampA = GetStampSet().GetStamp(m_stampToSubstitute);
				const Stamp& stampB = GetStampSet().GetStamp(m_selectedStamp);

				if(stampA.GetWidth() == stampB.GetWidth() && stampA.GetHeight() == stampB.GetHeight())
				{
					//Substitute stamp
					m_project->SubstituteStamp(GetStampSetId(), m_stampToSubstitute, m_selectedStamp);

					//Delete stamp
					m_project->DeleteStamp(GetStampSetId(), m_stampToSubstitute);

					//Redraw stamps and map panels
					m_project->InvalidateStamps(true);
					m_mainWindow->RefreshPanel(MainWindow::ePanelStamps);
					m_mainWindow->RefreshPanel(MainWindow::ePanelMap);
					m_project->InvalidateStamps(false);
				}
				else
				{
					wxMessageBox("Substitute stamp's width/height does not match the original", "Error", wxOK);
				}
			}

			m_stampToSubstitute = InvalidStampId;
			m_mode = eModeSelect;
		}
	}

	if(buttonBits & eMouseRight)
	{
		//if(m_hoverStamp != InvalidStampId)
		{
			//Right-click menu
			wxMenu contextMenu;

			contextMenu.Append(eMenuEditCollision, wxString("Edit stamp collision/animation/tiles"));
			contextMenu.Append(eMenuSetBackground, wxString("Set as background stamp"));

			contextMenu.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&StampsPanel::OnContextMenuClick, NULL, this);
			PopupMenu(&contextMenu);
		}
	}

	//Redraw
	Refresh();
}

void StampsPanel::OnContextMenuClick(wxCommandEvent& event)
{
	if (event.GetId() == eMenuEditCollision)
	{
		//Show collision editor dialog
		if (m_hoverStamp != InvalidStampId)
		{
			DialogEditStamp dialog(*m_mainWindow, GetStampSetId(), m_hoverStamp, *m_project, *m_renderer, *m_glContext, *m_renderResources);
			dialog.ShowModal();
			m_contentsInvalid = true;
			Refresh();
		}
	}
	else if (event.GetId() == eMenuSetBackground)
	{
		GetStampSet().SetBackgroundStamp(m_hoverStamp);
	}
}

void StampsPanel::OnRender(ion::render::Renderer& renderer, const ion::Matrix4& cameraInverseMtx, const ion::Matrix4& projectionMtx, float& z, float zOffset)
{
	//Render canvas
	const StampSet& stampSet = GetStampSet();
	RenderCanvas(renderer, cameraInverseMtx, projectionMtx, z, stampSet.GetTilesetId());

	z += zOffset;

	//Render palette overlays
	RenderPaletteOverlays(renderer, cameraInverseMtx, projectionMtx, z);

	z += zOffset;

	//Render palette overlays
	RenderAnimationOverlays(renderer, cameraInverseMtx, projectionMtx, z);

	z += zOffset;

	//Render selected stamp
	if(m_selectedStamp != InvalidStampId)
	{
		const Stamp& stamp = stampSet.GetStamp(m_selectedStamp);
		ion::Vector2 size(stamp.GetWidth(), stamp.GetHeight());
		const ion::Colour& colour = m_renderResources->GetColour(RenderResources::eColourSelected);
		RenderBox(m_selectedStampPos, size, colour, renderer, cameraInverseMtx, projectionMtx, z);
	}

	z += zOffset;

	//Render mouse hover stamp
	if(m_hoverStamp != InvalidStampId && m_hoverStamp != m_selectedStamp)
	{
		const Stamp& stamp = GetStampSet().GetStamp(m_hoverStamp);
		ion::Vector2 size(stamp.GetWidth(), stamp.GetHeight());
		const ion::Colour& colour = m_renderResources->GetColour(RenderResources::eColourHighlight);
		RenderBox(m_hoverStampPos, size, colour, renderer, cameraInverseMtx, projectionMtx, z);
	}

	z += zOffset;

	//Render grid
	if(m_project->GetShowGrid())
	{
		RenderGrid(renderer, cameraInverseMtx, projectionMtx, z);
	}

	z += zOffset;

	//Render outlines
	if(m_project->GetShowStampOutlines())
	{
		RenderStampOutlines(renderer, cameraInverseMtx, projectionMtx, z);
	}
}

void StampsPanel::RenderPaletteOverlays(ion::render::Renderer& renderer, const ion::Matrix4& cameraInverseMtx, const ion::Matrix4& projectionMtx, float z)
{
	const int tileWidth = m_project->GetPlatformConfig().tileWidth;
	const int tileHeight = m_project->GetPlatformConfig().tileHeight;
	const int stampWidth = m_project->GetPlatformConfig().stampWidth;
	const int stampHeight = m_project->GetPlatformConfig().stampHeight;
	const ion::Vector2i tileSizePx(m_project->GetPlatformConfig().tileWidth, m_project->GetPlatformConfig().tileHeight);
	const ion::Vector2i stampSizePx = ion::Vector2i(stampWidth, stampHeight) * tileSizePx;

	const StampSet& stampSet = GetStampSet();

	for (const auto& stampPlacement : m_stampPosMap)
	{
		const Stamp& stamp = stampSet.GetStamp(stampPlacement.first);
		for (const auto& region : stamp.GetOverlays())
		{
			//Render spriteSheet
			ion::render::Primitive* primitive = m_primitiveStampOverlays[region.first];
			ion::render::Material* material = m_renderResources->GetMaterial(stampPlacement.first, region.first);
			material->SetDiffuseColour(ion::Colour(1.0f, 1.0f, 1.0f, 1.0f));

			float x = stampPlacement.second.x + region.second.topLeft.x;
			float y = stampPlacement.second.y + region.second.topLeft.y;
			float width = (region.second.bottomRight.x - region.second.topLeft.x + 1);
			float height = (region.second.bottomRight.y - region.second.topLeft.y + 1);

			ion::Matrix4 matrix;
			float bottom = (float)m_canvasSize.y - y - height;
			ion::Vector3 translation((x - ((float)m_canvasSize.x / 2.0f) + (width / 2.0f)), (bottom - ((float)m_canvasSize.y / 2.0f) + (height / 2.0f)), z);
			matrix.SetTranslation(translation * ion::Vector3(tileWidth, tileHeight, 1.0f));

			renderer.BindMaterial(*material, matrix, cameraInverseMtx, projectionMtx);
			renderer.DrawVertexBuffer(primitive->GetVertexBuffer(), primitive->GetIndexBuffer());
			renderer.UnbindMaterial(*material);
		}
	}
}

void StampsPanel::RenderAnimationOverlays(ion::render::Renderer& renderer, const ion::Matrix4& cameraInverseMtx, const ion::Matrix4& projectionMtx, float z)
{
	const int tileWidth = m_project->GetPlatformConfig().tileWidth;
	const int tileHeight = m_project->GetPlatformConfig().tileHeight;
	const int stampWidth = m_project->GetPlatformConfig().stampWidth;
	const int stampHeight = m_project->GetPlatformConfig().stampHeight;
	const ion::Vector2i tileSizePx(m_project->GetPlatformConfig().tileWidth, m_project->GetPlatformConfig().tileHeight);
	const ion::Vector2i stampSizePx = ion::Vector2i(stampWidth, stampHeight) * tileSizePx;

	const StampSet& stampSet = GetStampSet();

	for (const auto& stampPlacement : m_stampPosMap)
	{
		const Stamp& stamp = stampSet.GetStamp(stampPlacement.first);
		for (const auto& anim : stamp.GetStampAnims())
		{
			//Render spriteSheet
			ion::render::Primitive* primitive = m_primitiveStampOverlays[anim.second.spriteAnimId];
			ion::render::Material* material = m_renderResources->GetMaterial(stampPlacement.first, anim.second.spriteAnimId);
			const Actor* actor = m_project->GetActor(anim.second.actorId);
			const SpriteSheet* sheet = actor->GetSpriteSheet(anim.second.spriteSheetId);
			material->SetDiffuseColour(ion::Colour(1.0f, 1.0f, 1.0f, 1.0f));

			float x = stampPlacement.second.x + anim.second.position.x;
			float y = stampPlacement.second.y + anim.second.position.y;
			float width = sheet->GetWidthTiles();
			float height = sheet->GetHeightTiles();

			ion::Matrix4 matrix;
			float bottom = (float)m_canvasSize.y - y - height;
			ion::Vector3 translation((x - ((float)m_canvasSize.x / 2.0f) + (width / 2.0f)), (bottom - ((float)m_canvasSize.y / 2.0f) + (height / 2.0f)), z);
			matrix.SetTranslation(translation * ion::Vector3(tileWidth, tileHeight, 1.0f));

			renderer.BindMaterial(*material, matrix, cameraInverseMtx, projectionMtx);
			renderer.DrawVertexBuffer(primitive->GetVertexBuffer(), primitive->GetIndexBuffer());
			renderer.UnbindMaterial(*material);
		}
	}
}

void StampsPanel::Refresh(bool eraseBackground, const wxRect *rect)
{
	if(!m_mainWindow->IsRefreshLocked())
	{
		m_contentsInvalid |= m_project->StampsAreInvalidated();

		if(m_forceRefresh || m_contentsInvalid)
		{
			m_stampSetId = m_project->GetEditingMap().GetStampSetId();
			m_hoverStamp = InvalidStampId;
			m_selectedStamp = InvalidStampId;
		}

		ViewPanel::Refresh(eraseBackground, rect);
	}
}

ion::Vector2i StampsPanel::CalcCanvasSize()
{
	std::vector<std::pair<StampId, ion::Vector2i>> stampPosMap;
	ion::Vector2i selectedStampPos;
	return CalculateStampArrangement(ion::Vector2(m_panelSize.x, m_panelSize.y), stampPosMap, selectedStampPos);
}

ion::Vector2i StampsPanel::CalculateStampArrangement(const ion::Vector2& panelSize, std::vector<std::pair<StampId, ion::Vector2i>>& stampPosMap, ion::Vector2i& selectedStampPos) const
{
	const int tileWidth = m_project->GetPlatformConfig().tileWidth;
	const int tileHeight = m_project->GetPlatformConfig().tileHeight;

	//Fit canvas to panel
	ion::Vector2i canvasSize;
	canvasSize.x = ion::maths::Ceil(panelSize.x / tileWidth);
	canvasSize.y = ion::maths::Ceil(panelSize.y / tileHeight);

	//Clear stamp pos map
	stampPosMap.clear();

	//Sort by size, and find widest stamp
	struct SortedStamp
	{
		int size;
		StampId id;
		const Stamp* stamp;
	};

	std::vector<SortedStamp> stampsSorted;
	stampsSorted.reserve(GetStampSet().GetStampCount());

	for(TStampMap::const_iterator it = GetStampSet().GetStamps().begin(), end = GetStampSet().GetStamps().end(); it != end; ++it)
	{
		const Stamp& stamp = it->second;
		int size = stamp.GetWidth() * stamp.GetHeight();
		stampsSorted.push_back(SortedStamp({ size, it->first, &stamp }));

		//If wider than current canvas width, grow canvas
		canvasSize.x = ion::maths::Max(canvasSize.x, it->second.GetWidth());
	}

	std::sort(stampsSorted.begin(), stampsSorted.end(), [](const SortedStamp& a, SortedStamp& b) { return a.size < b.size; });

	ion::Vector2i currPos;
	int rowHeight = 1;

	for(int i = 0; i < stampsSorted.size(); i++)
	{
		const Stamp& stamp = *stampsSorted[i].stamp;
		ion::Vector2i stampSize(stamp.GetWidth(), stamp.GetHeight());
		ion::Vector2i stampPos;

		if(currPos.x + stampSize.x > canvasSize.x)
		{
			//Can't fit on this line, advance Y by tallest stamp on current row
			currPos.y += rowHeight;

			//Reset column
			currPos.x = stampSize.x;

			//Reset current row height
			rowHeight = stampSize.y;

			//Set stamp pos
			stampPos.x = 0;
			stampPos.y = currPos.y;
		}
		else
		{
			//Set stamp pos
			stampPos = currPos;

			//Next column
			currPos.x += stampSize.x;
		}

		//Record tallest stamp on current row
		rowHeight = ion::maths::Max(rowHeight, stampSize.y);

		//If Y pos + height extends beyond canvas height, grow canvas
		canvasSize.y = ion::maths::Max(canvasSize.y, currPos.y + rowHeight);

		//Add stamp to position map
		stampPosMap.push_back(std::make_pair(stampsSorted[i].id, stampPos));

		//If this is the currently selected stamp, update position
		if(stampsSorted[i].id == m_selectedStamp)
		{
			selectedStampPos = stampPos;
		}
	}

	return canvasSize;
}

void StampsPanel::OnResize(wxSizeEvent& event)
{
	if (!m_mainWindow->IsRefreshLocked())
	{
		if (event.GetSize().x != m_panelSize.x || event.GetSize().y != m_panelSize.y)
		{
			PaintContents();
			Refresh();
		}
	}

	ViewPanel::OnResize(event);
}

void StampsPanel::PaintContents()
{
	CalculateStampArrangement(ion::Vector2(m_panelSize.x, m_panelSize.y), m_stampPosMap, m_selectedStampPos);

	const StampSet& stampSet = GetStampSet();
	TilesetId tilesetId = stampSet.GetTilesetId();

	for(int i = 0; i < m_stampPosMap.size(); i++)
	{
		if (m_stampPosMap[i].first != InvalidStampId)
		{
			const Stamp& stamp = stampSet.GetStamp(m_stampPosMap[i].first);
			PaintStamp(tilesetId, stamp, m_stampPosMap[i].second.x, m_stampPosMap[i].second.y, 0);
		}
	}

	//Reset zoom/pan
	ResetZoomPan();
}

void StampsPanel::RenderStampOutlines(ion::render::Renderer& renderer, const ion::Matrix4& cameraInverseMtx, const ion::Matrix4& projectionMtx, float z)
{
	ion::Matrix4 worldViewProjMtx;
	ion::Matrix4 outlineMtx;
	ion::render::Shader* shader = m_renderResources->GetShader(RenderResources::eShaderFlatColour);
	ion::render::Shader::ParamHndl<ion::Matrix4> worldViewProjParamV = shader->CreateParamHndl<ion::Matrix4>("gWorldViewProjectionMatrix");

	ion::render::Primitive* primitive = m_renderResources->GetPrimitive(RenderResources::ePrimitiveTileLineQuad);
	ion::render::Material* material = m_renderResources->GetMaterial(RenderResources::eMaterialFlatColour);
	const ion::Colour& colour = m_renderResources->GetColour(RenderResources::eColourOutline);

	material->SetDiffuseColour(colour);
	renderer.BindMaterial(*material, outlineMtx, cameraInverseMtx, projectionMtx);

	for(int i = 0; i < m_stampPosMap.size(); i++)
	{
		if(m_stampPosMap[i].first != InvalidStampId)
		{
			const Stamp& stamp = GetStampSet().GetStamp(m_stampPosMap[i].first);
			outlineMtx = m_renderResources->CalcBoxMatrix(m_stampPosMap[i].second, ion::Vector2i(stamp.GetWidth(), stamp.GetHeight()), m_canvasSize, z);
			worldViewProjMtx = outlineMtx * cameraInverseMtx * projectionMtx;
			worldViewProjParamV.SetValue(worldViewProjMtx);

			renderer.DrawVertexBuffer(primitive->GetVertexBuffer());
		}
	}

	renderer.UnbindMaterial(*material);
}
