#pragma once
namespace SOURCESDK { namespace CS2 { struct ISource2EngineToClient {
 virtual void ExecuteClientCmd(int, const char*, bool)=0; virtual const char* GetLevelNameShort()=0; virtual bool IsPlayingDemo()=0; }; } }
