foreach ($n in 'skill2','skill1','attack1','death','skill3','neutral','walk','dead','gethit'){
 python -m assetkit.monster3d review stretch --work . --round 3 stage/overlay --clip $n
}
