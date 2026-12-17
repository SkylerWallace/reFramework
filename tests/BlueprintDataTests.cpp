#include "BlueprintData.h"
#include "BlueprintFixture.h"
#include <cassert>
#include <iostream>

using namespace settings::mcm;

int main() {
    auto meta=Fixture{}.Meta(),config=Fixture{}.Config();
    BlueprintData result;
    assert(ReadBlueprintData(config,result));
    assert(ReadBlueprintData(meta,result));
    assert(result.configPlugin==L"Demo" &&
           result.options.at(0).kind==BlueprintKind::Boolean &&
           result.options.at(1).kind==BlueprintKind::Integer &&
           result.options.at(2).kind==BlueprintKind::Float &&
           result.options.at(3).kind==BlueprintKind::String);
    assert(result.name==L"Demo" && result.author==L"Developer" &&
           result.description==L"Independent fixture" && result.version==L"1.1");
    assert(result.options.size()==4 && result.options[0].id==L"Switch" &&
           result.options[0].label==L"Switch label" && result.options[0].value==L"On" &&
           result.options[1].value==L"37" && result.options[2].value==L"5" &&
           result.options[3].value==L"text");
    assert(ReadBlueprintData(config,result));
    assert(result.name==L"Demo" && result.options.size()==4);

    // Every rejected input must preserve both previously decoded sections.
    auto reject=[&](const Bytes& asset) {
        assert(!ReadBlueprintData(asset,result));
        assert(result.name==L"Demo" && result.options.size()==4 &&
               result.options.back().value==L"text");
    };
    reject({});
    reject(Fixture{}.Config(9));
    reject(Fixture{}.Config(3,true));
    auto body=Get(config,52)+Get(config,56);
    for (auto offset : {size_t(0),size_t(28),size_t(44),body,body+16,body+45,body+82}) {
        auto corrupt=config;
        Set(corrupt,offset,0x80000000);
        reject(corrupt);
    }
    auto unversioned=meta;
    Set(unversioned,16,8192);
    reject(unversioned);
    auto truncated=meta;
    truncated.pop_back();
    Set(truncated,Get(meta,44)+8,Get(meta,Get(meta,44)+8)-1,8);
    reject(truncated);
    auto empty=Fixture{}.Export("DA_ModConfig");
    assert(ReadBlueprintData(empty,result) && result.options.empty() && result.name==L"Demo");
    std::cout<<"Blueprint tagged metadata, default values, and bounds checks passed\n";
}
