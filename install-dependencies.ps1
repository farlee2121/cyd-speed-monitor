## WARNING: if you installed the arduino-cli snap, it won't share state with the arduino-cli used by the vscode
##          You'll either need to set "arduino.commandPath" in ./.vscode/settings.json 
##          or run these commands against the arduino-cli copy in the vscode-arduino extension directory


## UPDATE: as of arduino-cli 1.5.1, they support a project file (sketch.yaml) for declarative reproducable builds. Just run `arduino-cli compile` from the project directory and it'll pick up the sketch.yaml 

arduino-cli core install esp32
arduino-cli lib install SD
