#include "SpriteCommon.h"
#include "DirectXCommon.h"

void SpriteCommon::Initialize(DirectXCommon* dxCommon_) {
	dxCommon_ = dxCommon_;
	CreateGraphicsPipelineState();
}

void SpriteCommon::CommonDrawSetting() {
	auto commandList = dxCommon_->GetCommandList();

	//ルートシグネチャをセットするコマンド
	commandList->SetPipelineState(pipelineState_.Get());

	//グラフィックスパイプラインステートをセットするコマンド
	commandList->SetPipelineState(pipelineState_.Get());

	//プリミティブトポロジーをセットするコマンド
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}