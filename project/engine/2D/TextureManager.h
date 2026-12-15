#pragma once
#include <string>
#include <d3d12.h>
#include <wrl.h>
#include <cstdint>
#include <vector>
#include "DirectXCommon.h"

class TextureManager {
public:
	// シングルトンインスタンスの取得
	static TextureManager* GetInstance();
	// 終了
	void Finalize();	
	//初期化
	void Initialize(DirectXCommon*dxCommon);
	//テクスチャファイルの読み込み
	void LoadTexture(const std::string& filePath);
	//メタデータの取得
	const DirectX::TexMetadata& GetMetaData(uint32_t textureIndex);
	D3D12_GPU_DESCRIPTOR_HANDLE GetSrvHandleGPU(uint32_t textureIndex);
private:
	DirectXCommon* dxCommon_ = nullptr;
	// テクスチャ1枚分のデータ
	struct TextureData {
		std::string filePath;
		DirectX::TexMetadata metaData;
		Microsoft::WRL::ComPtr<ID3D12Resource> resource;
		D3D12_CPU_DESCRIPTOR_HANDLE srvHandleCPU;
		D3D12_GPU_DESCRIPTOR_HANDLE srvHandleGPU;
	};

	static TextureManager* instance;

	TextureManager() = default;
	~TextureManager() = default;
	TextureManager(const TextureManager&) = delete;
	TextureManager& operator=(const TextureManager&) = delete;
	std::vector<TextureData>textureDatas;
	
};