#pragma once
#include <d3d12.h>
#include <wrl.h>

class DirectXCommon;
class SpriteCommon {
public:
	void Initialize(DirectXCommon* dxCommon);
	//共通描画設定
	void CommonDrawSetting();
public:
	DirectXCommon* GetDxCommon()const { return dxCommon_; }		
private:
	//ルートシグネチャ
	void CreateRootSignature();
	//グラフィックスパイプライン
	void CreateGraphicsPipelineState();

private:
	DirectXCommon* dxCommon_;

	Microsoft::WRL::ComPtr<ID3D12RootSignature>rootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState>pipelineState_;
};

